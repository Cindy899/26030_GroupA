/*
 * gui_win32.c  -  Windows window (Win32 API) for the Moisture Rule Compiler
 * Student : Jarwin Worquie Monboe   ID: 26233   Group: A
 *
 * Builds with plain MinGW gcc on Windows - no extra libraries needed:
 *   gcc -std=c11 -Wall -O2 -o moisture_gui.exe ast.c gui_win32.c -mwindows
 *
 * The window only reads the text boxes and shows results; all the real
 * work (parsing, AST, evaluation, code generation) is done in ast.c.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ast.h"

enum
{
    ID_RULE = 101,
    ID_VALUES,
    ID_COMPILE,
    ID_EVAL,
    ID_CLEAR,
    ID_PRE,
    ID_IN,
    ID_POST,
    ID_STATS,
    ID_RESULT,
    ID_TREE,
    ID_CODE
};

static HWND hRule, hValues, hPre, hIn, hPost, hStats, hResult, hTree, hCode;
static HFONT fontUI, fontMono, fontBold;
static Node *g_root = NULL; /* tree that is currently compiled */

/* ---------- helpers ---------- */
static void set_text(HWND h, const char *s)
{
    /* multi-line EDIT boxes need \r\n instead of \n */
    size_t n = strlen(s), extra = 0;
    for (size_t i = 0; i < n; i++)
        if (s[i] == '\n')
            extra++;
    char *buf = malloc(n + extra + 1);
    if (!buf)
        return;
    size_t k = 0;
    for (size_t i = 0; i < n; i++)
    {
        if (s[i] == '\n')
            buf[k++] = '\r';
        buf[k++] = s[i];
    }
    buf[k] = '\0';
    SetWindowTextA(h, buf);
    free(buf);
}

static void get_text(HWND h, char *buf, int size) { GetWindowTextA(h, buf, size); }

static HWND make(HWND parent, const char *cls, const char *text, DWORD style,
                 int x, int y, int w, int h, int id, HFONT font)
{
    HWND c = CreateWindowExA(strcmp(cls, "EDIT") == 0 ? WS_EX_CLIENTEDGE : 0,
                             cls, text, WS_CHILD | WS_VISIBLE | style,
                             x, y, w, h, parent, (HMENU)(INT_PTR)id, GetModuleHandle(NULL), NULL);
    SendMessageA(c, WM_SETFONT, (WPARAM)font, TRUE);
    return c;
}

/* every label/box is remembered so layout() can move it when the window resizes */
static HWND hTitle, hLabels[7], hBtn[3], hTreeLbl, hCodeLbl;
static int nLabels = 0;

static HWND row(HWND p, const char *label, int id, BOOL readonly)
{
    hLabels[nLabels++] = make(p, "STATIC", label, SS_RIGHT, 0, 0, 10, 10, 0, fontUI);
    return make(p, "EDIT", "", ES_AUTOHSCROLL | (readonly ? ES_READONLY : 0),
                0, 0, 10, 10, id, fontUI);
}

/* place everything for a client area of w x h pixels */
static void layout(int w, int h)
{
    const int m = 10, lw = 120, ex = m + lw + 10, ew = w - ex - m;
    HWND edits[7] = {hRule, hValues, hPre, hIn, hPost, hStats, hResult};
    int ys[7] = {40, 70, 140, 170, 200, 230, 260};

    MoveWindow(hTitle, m, 10, w - 2 * m, 22, TRUE);
    for (int i = 0; i < 7; i++)
    {
        MoveWindow(hLabels[i], m, ys[i] + 4, lw, 20, TRUE);
        MoveWindow(edits[i], ex, ys[i], ew, 24, TRUE);
    }
    int bw = (ew - 20) / 3;
    for (int i = 0; i < 3; i++)
        MoveWindow(hBtn[i], ex + i * (bw + 10), 102, bw, 28, TRUE);

    int half = (w - 3 * m) / 2, top = 315, ph = h - top - m;
    if (ph < 80)
        ph = 80;
    MoveWindow(hTreeLbl, m, 295, half, 18, TRUE);
    MoveWindow(hCodeLbl, 2 * m + half, 295, half, 18, TRUE);
    MoveWindow(hTree, m, top, half, ph, TRUE);
    MoveWindow(hCode, 2 * m + half, top, half, ph, TRUE);
}

static void clear_outputs(void)
{
    SetWindowTextA(hPre, "");
    SetWindowTextA(hIn, "");
    SetWindowTextA(hPost, "");
    SetWindowTextA(hStats, "");
    SetWindowTextA(hResult, "");
    SetWindowTextA(hTree, "");
    SetWindowTextA(hCode, "");
}

/* ---------- Compile AST ---------- */
static BOOL compile(void)
{
    char rule[512], values[512], err[256];
    ast_destroy(g_root); /* free the old tree first */
    g_root = NULL;
    clear_outputs();

    get_text(hRule, rule, sizeof rule);
    g_root = ast_parse(rule, err, sizeof err);
    if (!g_root)
    {
        char msg[300];
        snprintf(msg, sizeof msg, "ERROR: %s", err);
        SetWindowTextA(hResult, msg);
        set_text(hTree, "No tree built - fix the rule and compile again.");
        return FALSE;
    }

    StrBuf sb;
    sb_init(&sb);
    ast_preorder(g_root, &sb);
    SetWindowTextA(hPre, sb.data);
    sb.len = 0;
    sb.data[0] = '\0';
    ast_inorder(g_root, &sb);
    SetWindowTextA(hIn, sb.data);
    sb.len = 0;
    sb.data[0] = '\0';
    ast_postorder(g_root, &sb);
    SetWindowTextA(hPost, sb.data);

    char stats[96];
    snprintf(stats, sizeof stats, "Nodes = %d    Height = %d levels (%d edges)",
             ast_count_nodes(g_root), ast_height(g_root), ast_height(g_root) - 1);
    SetWindowTextA(hStats, stats);

    sb.len = 0;
    sb.data[0] = '\0';
    ast_print_tree(g_root, &sb);
    set_text(hTree, sb.data);

    Env env;
    get_text(hValues, values, sizeof values);
    if (env_parse(values, &env, err, sizeof err) != 0)
        env.count = 0;
    sb.len = 0;
    sb.data[0] = '\0';
    ast_gen_tac(g_root, &env, &sb);
    sb_printf(&sb, "\n");
    ast_gen_vm(g_root, &env, &sb);
    set_text(hCode, sb.data);
    sb_free(&sb);

    SetWindowTextA(hResult, "Compiled OK - press Evaluate");
    return TRUE;
}

/* ---------- Evaluate ---------- */
static void evaluate(void)
{
    if (!compile())
        return;
    char values[512], err[256], msg[320];
    Env env;
    int result, vm_result;

    get_text(hValues, values, sizeof values);
    if (env_parse(values, &env, err, sizeof err) != 0 ||
        ast_evaluate(g_root, &env, &result, err, sizeof err) != 0)
    {
        snprintf(msg, sizeof msg, "ERROR: %s", err);
        SetWindowTextA(hResult, msg);
        return;
    }
    int vm_ok = ast_run_vm(g_root, &env, &vm_result, err, sizeof err) == 0;
    snprintf(msg, sizeof msg, "%d (%s)  ->  irrigation %s     [stack VM: %d %s]",
             result, result ? "TRUE" : "FALSE", result ? "NEEDED" : "NOT needed",
             vm_ok ? vm_result : -1, (vm_ok && vm_result == result) ? "match" : "check");
    SetWindowTextA(hResult, msg);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_CREATE:
    {
        hTitle = make(hwnd, "STATIC", "Moisture Rule Compiler (Binary Tree AST)",
                      SS_CENTER, 0, 0, 10, 10, 0, fontBold);
        hRule = row(hwnd, "Moisture Rule:", ID_RULE, FALSE);
        hValues = row(hwnd, "Values (opt):", ID_VALUES, FALSE);
        hBtn[0] = make(hwnd, "BUTTON", "Compile AST", BS_PUSHBUTTON, 0, 0, 10, 10, ID_COMPILE, fontUI);
        hBtn[1] = make(hwnd, "BUTTON", "Evaluate", BS_PUSHBUTTON, 0, 0, 10, 10, ID_EVAL, fontUI);
        hBtn[2] = make(hwnd, "BUTTON", "Clear", BS_PUSHBUTTON, 0, 0, 10, 10, ID_CLEAR, fontUI);
        hPre = row(hwnd, "Pre-order:", ID_PRE, TRUE);
        hIn = row(hwnd, "In-order:", ID_IN, TRUE);
        hPost = row(hwnd, "Post-order:", ID_POST, TRUE);
        hStats = row(hwnd, "Nodes / Height:", ID_STATS, TRUE);
        hResult = row(hwnd, "Result:", ID_RESULT, TRUE);
        hTreeLbl = make(hwnd, "STATIC", "Moisture AST Binary Tree", 0, 0, 0, 10, 10, 0, fontUI);
        hCodeLbl = make(hwnd, "STATIC", "TAC / Stack VM Output", 0, 0, 0, 10, 10, 0, fontUI);
        DWORD ml = ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | ES_AUTOHSCROLL | WS_VSCROLL | WS_HSCROLL;
        hTree = make(hwnd, "EDIT", "", ml, 0, 0, 10, 10, ID_TREE, fontMono);
        hCode = make(hwnd, "EDIT", "", ml, 0, 0, 10, 10, ID_CODE, fontMono);

        SetWindowTextA(hRule, "(moisture < 35 || dry_soil == 1) && !soil_wet");
        SetWindowTextA(hValues, "moisture=32, dry_soil=0, soil_wet=0");
        return 0;
    }
    case WM_SIZE:
        layout(LOWORD(lp), HIWORD(lp));
        return 0;
    case WM_GETMINMAXINFO:
        ((MINMAXINFO *)lp)->ptMinTrackSize.x = 700;
        ((MINMAXINFO *)lp)->ptMinTrackSize.y = 520;
        return 0;
    case WM_COMMAND:
        switch (LOWORD(wp))
        {
        case ID_COMPILE:
            compile();
            break;
        case ID_EVAL:
            evaluate();
            break;
        case ID_CLEAR:
            ast_destroy(g_root);
            g_root = NULL;
            SetWindowTextA(hRule, "");
            SetWindowTextA(hValues, "");
            clear_outputs();
            break;
        }
        return 0;
    case WM_DESTROY:
        ast_destroy(g_root); /* no leaks when the window closes */
        g_root = NULL;
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR cmd, int show)
{
    (void)hPrev;
    (void)cmd;
    fontUI = CreateFontA(-15, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                         CLEARTYPE_QUALITY, 0, "Segoe UI");
    fontBold = CreateFontA(-16, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                           CLEARTYPE_QUALITY, 0, "Segoe UI");
    fontMono = CreateFontA(-14, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                           CLEARTYPE_QUALITY, FIXED_PITCH, "Consolas");

    WNDCLASSA wc = {0};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = "MoistureRuleCompiler";
    RegisterClassA(&wc);

    /* start at the designed size, but never bigger than the screen
       (laptops with 125%/150% scaling have less room) */
    RECT work;
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
    RECT r = {0, 0, 980, 690};
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    int ww = r.right - r.left, wh = r.bottom - r.top;
    int sw = work.right - work.left, sh = work.bottom - work.top;
    if (ww > sw)
        ww = sw;
    if (wh > sh)
        wh = sh;
    HWND hwnd = CreateWindowA("MoistureRuleCompiler",
                              "Moisture Rule Compiler (Binary Tree AST) - Jarwin W. Monboe | 26233 | Group A",
                              WS_OVERLAPPEDWINDOW, /* resizable, with maximize button */
                              work.left + (sw - ww) / 2, work.top + (sh - wh) / 2, ww, wh,
                              NULL, NULL, hInst, NULL);
    ShowWindow(hwnd, show);
    UpdateWindow(hwnd);

    MSG m;
    while (GetMessageA(&m, NULL, 0, 0) > 0)
    {
        TranslateMessage(&m);
        DispatchMessageA(&m);
    }
    return 0;
}
