/*
 * eternal.c — Eternal mod overlay for CounterFlame (v2)
 *
 * v2 fixes:
 *   - NO ObjC in constructor — only pthread_create (fixes crashes)
 *   - Passthrough root view — game receives all touches outside menu
 *   - Window NOT made key — game window keeps key status
 *   - UI redesigned: dark glass card style with module cards
 *
 * Features:
 *   1. Win Round — one-shot round win
 *   2. Auto Win  — toggle auto round win every tick
 *   3. Noclip    — toggle fly-through-walls
 *
 * Compile:
 *   clang -target arm64-apple-ios15.0 -shared -O2 \
 *         -fuse-ld=lld -undefined dynamic_lookup -nostdlib \
 *         -o eternal.dylib eternal.c
 */

/* ===== TYPES ===== */
typedef unsigned long      size_t;
typedef int                int32_t;
typedef unsigned int       uint32_t;
typedef unsigned long long uint64_t;
typedef long long          int64_t;
typedef long               intptr_t;
typedef unsigned long      uintptr_t;
typedef _Bool              bool;
#define true  1
#define false 0
#define NULL  ((void*)0)
#define RTLD_DEFAULT ((void*)-2)
#define RTLD_NOW     2

/* ===== EXTERNALS ===== */
extern void *dlsym(void *handle, const char *symbol);
extern void *dlopen(const char *path, int mode);
extern int   usleep(unsigned int usec);
extern size_t strlen(const char *s);
extern void *memset(void *s, int c, size_t n);

typedef void *pthread_t;
typedef void *pthread_attr_t;
extern int pthread_create(pthread_t *, const pthread_attr_t *,
                          void *(*)(void *), void *);

/* ===== OBJC RUNTIME ===== */
typedef void *id;
typedef void *Class;
typedef void *SEL;
typedef void *IMP;

static id    (*_msg)(id, SEL, ...)                        = NULL;
static Class (*_cls)(const char *)                        = NULL;
static SEL   (*_sel)(const char *)                        = NULL;
static Class (*_allocPair)(Class, const char *, size_t)   = NULL;
static bool  (*_addMethod)(Class, SEL, IMP, const char *) = NULL;
static void  (*_regPair)(Class)                           = NULL;

/* arm64 geometry */
typedef struct { double x, y; } CGPoint;
typedef struct { double w, h; } CGSize;
typedef struct { CGPoint o; CGSize s; } CGRect;

static CGRect CGRectMake(double x, double y, double w, double h) {
    CGRect r; r.o.x = x; r.o.y = y; r.s.w = w; r.s.h = h; return r;
}

/* typed msgSend casts */
typedef id    (*msg0_t)(id, SEL);
typedef id    (*msg1_t)(id, SEL, void*);
typedef id    (*msgI_t)(id, SEL, int64_t);
typedef id    (*msgR_t)(id, SEL, CGRect);
typedef id    (*msg4D_t)(id, SEL, double, double, double, double);
typedef id    (*msg1I_t)(id, SEL, void*, uint64_t);
typedef void  (*msgV0_t)(id, SEL);
typedef void  (*msgV1_t)(id, SEL, void*);
typedef void  (*msgVB_t)(id, SEL, bool);
typedef void  (*msgVD_t)(id, SEL, double);
typedef void  (*msgVI_t)(id, SEL, int64_t);
typedef void  (*msgVR_t)(id, SEL, CGRect);
typedef void  (*msgV3_t)(id, SEL, id, id, bool);
typedef CGPoint (*msgPt_t)(id, SEL, CGPoint, id);
typedef CGRect  (*msgRc_t)(id, SEL);

#define S(n)       _sel(n)
#define C(n)       _cls(n)
#define M0(o,s)    ((msg0_t)_msg)((o), S(s))
#define M1(o,s,a)  ((msg1_t)_msg)((o), S(s), (void*)(a))
#define MR(o,s,r)  ((msgR_t)_msg)((o), S(s), (r))
#define MI(o,s,i)  ((msgI_t)_msg)((o), S(s), (int64_t)(i))
#define V0(o,s)    ((msgV0_t)_msg)((o), S(s))
#define V1(o,s,a)  ((msgV1_t)_msg)((o), S(s), (void*)(a))
#define VB(o,s,b)  ((msgVB_t)_msg)((o), S(s), (bool)(b))
#define VD(o,s,d)  ((msgVD_t)_msg)((o), S(s), (double)(d))
#define VI(o,s,i)  ((msgVI_t)_msg)((o), S(s), (int64_t)(i))

/* ===== IL2CPP ===== */
typedef void Il2CppDomain;
typedef void Il2CppAssembly;
typedef void Il2CppImage;
typedef void Il2CppClass;
typedef void Il2CppMethodInfo;
typedef void Il2CppObject;

typedef Il2CppDomain*     (*il2cpp_domain_get_t)(void);
typedef Il2CppAssembly**  (*il2cpp_domain_get_assemblies_t)(Il2CppDomain*, size_t*);
typedef Il2CppImage*      (*il2cpp_assembly_get_image_t)(Il2CppAssembly*);
typedef Il2CppClass*      (*il2cpp_class_from_name_t)(Il2CppImage*, const char*, const char*);
typedef Il2CppMethodInfo* (*il2cpp_class_get_method_from_name_t)(Il2CppClass*, const char*, int);
typedef Il2CppObject*     (*il2cpp_runtime_invoke_t)(Il2CppMethodInfo*, void*, void**, void**);

static il2cpp_domain_get_t                 fn_domain_get;
static il2cpp_domain_get_assemblies_t      fn_domain_get_assemblies;
static il2cpp_assembly_get_image_t         fn_assembly_get_image;
static il2cpp_class_from_name_t            fn_class_from_name;
static il2cpp_class_get_method_from_name_t fn_class_get_method;
static il2cpp_runtime_invoke_t             fn_runtime_invoke;

static Il2CppMethodInfo *m_SetNoclip     = NULL;
static Il2CppMethodInfo *m_ApplyRoundOut = NULL;
static Il2CppMethodInfo *m_AfterWin      = NULL;

/* ===== FEATURE STATE (exported) ===== */
volatile int   g_eternal_autowin  __attribute__((visibility("default"))) = 0;
volatile int   g_eternal_noclip   __attribute__((visibility("default"))) = 0;
volatile float g_eternal_flyspeed __attribute__((visibility("default"))) = 5.0f;
volatile int   g_eternal_ready    __attribute__((visibility("default"))) = 0;

/* ===== UI STATE ===== */
static id   g_window     = NULL;
static id   g_panel      = NULL;
static id   g_fabBtn     = NULL;
static id   g_handler    = NULL;
static id   g_winBtn     = NULL;
static id   g_noclipBtn  = NULL;
static id   g_autowinBtn = NULL;
static id   g_statusLbl  = NULL;
static bool g_panel_visible = false;

/* ===== HELPERS ===== */
static id nsstr(const char *s) {
    return ((msg1_t)_msg)(C("NSString"), S("stringWithUTF8String:"), (void*)s);
}
static id rgba(double r, double g, double b, double a) {
    return ((msg4D_t)_msg)(C("UIColor"), S("colorWithRed:green:blue:alpha:"), r, g, b, a);
}
static id font_bold(double sz) {
    return ((id(*)(id,SEL,double,double))_msg)(
        C("UIFont"), S("systemFontOfSize:weight:"), sz, 0.4);
}
static id font_med(double sz) {
    return ((id(*)(id,SEL,double,double))_msg)(
        C("UIFont"), S("systemFontOfSize:weight:"), sz, 0.23);
}
static id font_reg(double sz) {
    return ((id(*)(id,SEL,double,double))_msg)(
        C("UIFont"), S("systemFontOfSize:weight:"), sz, 0.0);
}

/* ===== IL2CPP RESOLUTION ===== */
static int resolve_il2cpp(void) {
    void *uf = dlopen(
        "@executable_path/Frameworks/UnityFramework.framework/UnityFramework",
        RTLD_NOW);
    if (!uf) uf = RTLD_DEFAULT;

    fn_domain_get            = dlsym(uf, "il2cpp_domain_get");
    fn_domain_get_assemblies = dlsym(uf, "il2cpp_domain_get_assemblies");
    fn_assembly_get_image    = dlsym(uf, "il2cpp_assembly_get_image");
    fn_class_from_name       = dlsym(uf, "il2cpp_class_from_name");
    fn_class_get_method      = dlsym(uf, "il2cpp_class_get_method_from_name");
    fn_runtime_invoke        = dlsym(uf, "il2cpp_runtime_invoke");

    if (!fn_domain_get || !fn_domain_get_assemblies || !fn_class_from_name ||
        !fn_class_get_method || !fn_runtime_invoke)
        return -1;

    Il2CppDomain *dom = NULL;
    for (int i = 0; i < 300 && !dom; i++) { usleep(100000); dom = fn_domain_get(); }
    if (!dom) return -2;

    size_t cnt = 0;
    Il2CppAssembly **asms = fn_domain_get_assemblies(dom, &cnt);
    if (!asms || cnt == 0) return -3;

    Il2CppClass *kCheat = NULL, *kMatch = NULL;
    const char *ns[] = { "ScarletWork.Game", "", NULL };

    for (size_t a = 0; a < cnt && (!kCheat || !kMatch); a++) {
        Il2CppImage *img = fn_assembly_get_image
            ? fn_assembly_get_image(asms[a]) : NULL;
        if (!img) continue;
        for (int n = 0; ns[n]; n++) {
            if (!kCheat) kCheat = fn_class_from_name(img, ns[n], "CheatCommands");
            if (!kMatch) kMatch = fn_class_from_name(img, ns[n], "MatchStateMachine");
        }
    }

    if (kCheat) m_SetNoclip = fn_class_get_method(kCheat, "SetNoclip", 1);
    if (kMatch) {
        m_ApplyRoundOut = fn_class_get_method(kMatch, "ApplyRoundOutcome", 0);
        if (!m_ApplyRoundOut)
            m_ApplyRoundOut = fn_class_get_method(kMatch, "ApplyRoundOutcome", -1);
        m_AfterWin = fn_class_get_method(kMatch, "AfterWin", 0);
        if (!m_AfterWin)
            m_AfterWin = fn_class_get_method(kMatch, "AfterWin", -1);
    }
    return 0;
}

/* ===== FEATURE EXECUTION ===== */
static void do_autowin(void) {
    if (!m_ApplyRoundOut) return;
    void *exc = NULL;
    fn_runtime_invoke(m_ApplyRoundOut, NULL, NULL, &exc);
    if (m_AfterWin && !exc)
        fn_runtime_invoke(m_AfterWin, NULL, NULL, &exc);
}

static void do_noclip(bool on) {
    if (!m_SetNoclip) return;
    int32_t val = on ? 1 : 0;
    void *args[1] = { &val };
    void *exc = NULL;
    fn_runtime_invoke(m_SetNoclip, NULL, args, &exc);
}

/* ===== TOGGLE BUTTON STATE ===== */
static void update_toggle(id btn, bool on) {
    if (!btn || !_msg) return;
    if (on) {
        V1(btn, "setBackgroundColor:", rgba(0.55, 0.36, 0.97, 0.25));
        ((msg1I_t)_msg)(btn, S("setTitle:forState:"),
            nsstr("\xe2\x97\x8f"), 0); /* ● */
        ((msg1I_t)_msg)(btn, S("setTitleColor:forState:"),
            rgba(0.65, 0.46, 1.0, 1.0), 0);
        id l = M0(btn, "layer");
        V1(l, "setBorderColor:", M0(rgba(0.55, 0.36, 0.97, 0.6), "CGColor"));
    } else {
        V1(btn, "setBackgroundColor:", rgba(0.14, 0.14, 0.17, 1.0));
        ((msg1I_t)_msg)(btn, S("setTitle:forState:"),
            nsstr("\xe2\x97\x8b"), 0); /* ○ */
        ((msg1I_t)_msg)(btn, S("setTitleColor:forState:"),
            rgba(0.50, 0.50, 0.55, 1.0), 0);
        id l = M0(btn, "layer");
        V1(l, "setBorderColor:", M0(rgba(0.20, 0.20, 0.24, 1.0), "CGColor"));
    }
}

/* ===== PASSTHROUGH HIT TEST ===== */
/*
 * EternalRootView overrides hitTest:withEvent: to return nil
 * for touches outside our controls — the game window below
 * receives those touches.
 */
static id hitTest_passthrough(id self, SEL cmd, CGPoint point, id event) {
    /* check FAB button */
    if (g_fabBtn) {
        CGPoint lp = ((msgPt_t)_msg)(
            g_fabBtn, S("convertPoint:fromView:"), point, self);
        id hit = ((id(*)(id,SEL,CGPoint,id))_msg)(
            g_fabBtn, S("hitTest:withEvent:"), lp, event);
        if (hit) return hit;
    }

    /* check panel (only when visible) */
    if (g_panel_visible && g_panel) {
        CGPoint lp = ((msgPt_t)_msg)(
            g_panel, S("convertPoint:fromView:"), point, self);
        id hit = ((id(*)(id,SEL,CGPoint,id))_msg)(
            g_panel, S("hitTest:withEvent:"), lp, event);
        if (hit) return hit;
    }

    return NULL; /* pass through to game */
}

/* ===== UI HANDLERS ===== */
static void fab_tapped(id self, SEL cmd, id sender) {
    (void)self; (void)cmd; (void)sender;
    g_panel_visible = !g_panel_visible;
    VB(g_panel, "setHidden:", !g_panel_visible);

    id title = g_panel_visible
        ? nsstr("\xc3\x97")   /* × close */
        : nsstr("\xe2\x9c\xa6"); /* ✦ */
    ((msg1I_t)_msg)(g_fabBtn, S("setTitle:forState:"), title, 0);
}

static void win_tapped(id self, SEL cmd, id sender) {
    (void)self; (void)cmd; (void)sender;
    do_autowin();
    /* flash green */
    V1(g_winBtn, "setBackgroundColor:", rgba(0.15, 0.68, 0.38, 1.0));
    ((msg1I_t)_msg)(g_winBtn, S("setTitleColor:forState:"),
        rgba(1, 1, 1, 1), 0);
    ((void(*)(id,SEL,id,id,double))_msg)(
        g_handler, S("performSelector:withObject:afterDelay:"),
        (id)S("resetWin"), NULL, 0.35);
}

static void noclip_tapped(id self, SEL cmd, id sender) {
    (void)self; (void)cmd; (void)sender;
    g_eternal_noclip = !g_eternal_noclip;
    do_noclip(g_eternal_noclip);
    update_toggle(g_noclipBtn, g_eternal_noclip);
}

static void autowin_tapped(id self, SEL cmd, id sender) {
    (void)self; (void)cmd; (void)sender;
    g_eternal_autowin = !g_eternal_autowin;
    update_toggle(g_autowinBtn, g_eternal_autowin);
}

static void reset_win(id self, SEL cmd) {
    (void)self; (void)cmd;
    if (!g_winBtn) return;
    V1(g_winBtn, "setBackgroundColor:", rgba(0.14, 0.14, 0.17, 1.0));
    ((msg1I_t)_msg)(g_winBtn, S("setTitleColor:forState:"),
        rgba(0.50, 0.50, 0.55, 1.0), 0);
}

/* ===== STATUS UPDATE ===== */
static void update_status_label(void);

static void update_status_method(id self, SEL cmd) {
    (void)self; (void)cmd;
    update_status_label();
}

static void update_status_label(void) {
    if (!g_statusLbl || !_msg) return;
    const char *s = g_eternal_ready
        ? "\xe2\x9c\x85 IL2CPP linked \xe2\x80\xa2 ready"
        : "\xe2\x8f\xb3 Connecting to game...";
    V1(g_statusLbl, "setText:", nsstr(s));
    V1(g_statusLbl, "setTextColor:",
        g_eternal_ready ? rgba(0.35, 0.65, 0.40, 0.8) : rgba(0.40, 0.40, 0.44, 1.0));
}

/* ===== CARD BUILDER ===== */
static void make_card(id parent, double x, double y, double w, double h,
                      const char *icon, const char *title, const char *desc) {
    id card = MR(M0(C("UIView"), "alloc"), "initWithFrame:",
                 CGRectMake(x, y, w, h));
    V1(card, "setBackgroundColor:", rgba(0.09, 0.09, 0.11, 1.0));
    VB(card, "setUserInteractionEnabled:", false); /* let buttons on top get taps */
    id cl = M0(card, "layer");
    VD(cl, "setCornerRadius:", 10.0);
    VD(cl, "setBorderWidth:", 0.5);
    V1(cl, "setBorderColor:", M0(rgba(0.18, 0.18, 0.22, 1.0), "CGColor"));

    /* icon */
    id ic = MR(M0(C("UILabel"), "alloc"), "initWithFrame:",
               CGRectMake(12, (h - 26) / 2, 26, 26));
    V1(ic, "setText:", nsstr(icon));
    V1(ic, "setFont:", font_reg(18.0));
    V1(card, "addSubview:", ic);

    /* title */
    id tl = MR(M0(C("UILabel"), "alloc"), "initWithFrame:",
               CGRectMake(42, 10, w - 92, 20));
    V1(tl, "setText:", nsstr(title));
    V1(tl, "setTextColor:", rgba(0.92, 0.92, 0.94, 1.0));
    V1(tl, "setFont:", font_bold(12.5));
    V1(card, "addSubview:", tl);

    /* description */
    id dl = MR(M0(C("UILabel"), "alloc"), "initWithFrame:",
               CGRectMake(42, 30, w - 92, 16));
    V1(dl, "setText:", nsstr(desc));
    V1(dl, "setTextColor:", rgba(0.42, 0.42, 0.47, 1.0));
    V1(dl, "setFont:", font_reg(10.0));
    V1(card, "addSubview:", dl);

    V1(parent, "addSubview:", card);
}

static id make_btn(id parent, double cx, double cy, double cw, double ch,
                   const char *label, bool is_action) {
    double bw = 36.0, bh = 28.0;
    double bx = cx + cw - bw - 8.0;
    double by = cy + (ch - bh) / 2.0;

    id btn = MI(C("UIButton"), "buttonWithType:", 0);
    ((msgVR_t)_msg)(btn, S("setFrame:"), CGRectMake(bx, by, bw, bh));

    if (is_action) {
        V1(btn, "setBackgroundColor:", rgba(0.14, 0.14, 0.17, 1.0));
        ((msg1I_t)_msg)(btn, S("setTitleColor:forState:"),
            rgba(0.50, 0.50, 0.55, 1.0), 0);
    } else {
        V1(btn, "setBackgroundColor:", rgba(0.14, 0.14, 0.17, 1.0));
        ((msg1I_t)_msg)(btn, S("setTitleColor:forState:"),
            rgba(0.50, 0.50, 0.55, 1.0), 0);
    }
    ((msg1I_t)_msg)(btn, S("setTitle:forState:"), nsstr(label), 0);
    V1(M0(btn, "titleLabel"), "setFont:", font_bold(12.0));

    id bl = M0(btn, "layer");
    VD(bl, "setCornerRadius:", 7.0);
    VD(bl, "setBorderWidth:", 0.5);
    V1(bl, "setBorderColor:", M0(rgba(0.20, 0.20, 0.24, 1.0), "CGColor"));

    V1(parent, "addSubview:", btn);
    return btn;
}

/* ===== BUILD UI (runs on main thread) ===== */
static void build_ui(id self, SEL cmd) {
    (void)self; (void)cmd;

    id screen = M0(C("UIScreen"), "mainScreen");
    if (!screen) return;
    CGRect sb = ((msgRc_t)_msg)(screen, S("bounds"));
    double sw = sb.s.w, sh = sb.s.h;
    if (sw < 1 || sh < 1) return;

    /* ---- window ---- */
    g_window = MR(M0(C("UIWindow"), "alloc"), "initWithFrame:", sb);
    if (!g_window) return;
    VD(g_window, "setWindowLevel:", 10000000.0);
    V1(g_window, "setBackgroundColor:", rgba(0, 0, 0, 0));

    id vc = M0(M0(C("UIViewController"), "alloc"), "init");
    V1(g_window, "setRootViewController:", vc);

    /* passthrough root view */
    id root = MR(M0((id)C("EternalRootView"), "alloc"), "initWithFrame:", sb);
    V1(root, "setBackgroundColor:", rgba(0, 0, 0, 0));
    V1(vc, "setView:", root);

    /* ---- FAB button ---- */
    double fabSz = 44.0;
    double fabX  = sw - fabSz - 14.0;
    double fabY  = sh * 0.42;

    g_fabBtn = MI(C("UIButton"), "buttonWithType:", 0);
    ((msgVR_t)_msg)(g_fabBtn, S("setFrame:"),
        CGRectMake(fabX, fabY, fabSz, fabSz));
    V1(g_fabBtn, "setBackgroundColor:", rgba(0.07, 0.07, 0.09, 0.94));
    ((msg1I_t)_msg)(g_fabBtn, S("setTitle:forState:"),
        nsstr("\xe2\x9c\xa6"), 0); /* ✦ */
    ((msg1I_t)_msg)(g_fabBtn, S("setTitleColor:forState:"),
        rgba(0.60, 0.42, 1.0, 1.0), 0);
    V1(M0(g_fabBtn, "titleLabel"), "setFont:", font_bold(17.0));

    id fl = M0(g_fabBtn, "layer");
    VD(fl, "setCornerRadius:", 12.0);
    VB(g_fabBtn, "setClipsToBounds:", true);
    VD(fl, "setBorderWidth:", 0.5);
    V1(fl, "setBorderColor:", M0(rgba(0.22, 0.22, 0.28, 1.0), "CGColor"));

    ((void(*)(id,SEL,id,SEL,uint64_t))_msg)(
        g_fabBtn, S("addTarget:action:forControlEvents:"),
        g_handler, S("fabTapped:"), (uint64_t)64);
    V1(root, "addSubview:", g_fabBtn);

    /* ---- panel ---- */
    double pw = 240.0, ph = 300.0;
    double px = sw - pw - 14.0;
    double py = (sh - ph) / 2.0;

    g_panel = MR(M0(C("UIView"), "alloc"), "initWithFrame:",
                 CGRectMake(px, py, pw, ph));
    V1(g_panel, "setBackgroundColor:", rgba(0.05, 0.05, 0.065, 0.95));
    VB(g_panel, "setHidden:", true);

    id pl = M0(g_panel, "layer");
    VD(pl, "setCornerRadius:", 16.0);
    VB(g_panel, "setClipsToBounds:", true);
    VD(pl, "setBorderWidth:", 0.5);
    V1(pl, "setBorderColor:", M0(rgba(0.18, 0.18, 0.22, 1.0), "CGColor"));
    V1(root, "addSubview:", g_panel);

    /* ---- header ---- */
    double m = 14.0, cw = pw - m * 2;

    id titleLbl = MR(M0(C("UILabel"), "alloc"), "initWithFrame:",
                     CGRectMake(m, 14, cw, 22));
    V1(titleLbl, "setText:", nsstr("\xe2\x9c\xa6  ETERNAL"));
    V1(titleLbl, "setTextColor:", rgba(0.92, 0.92, 0.94, 1.0));
    V1(titleLbl, "setFont:", font_bold(16.0));
    V1(g_panel, "addSubview:", titleLbl);

    id verLbl = MR(M0(C("UILabel"), "alloc"), "initWithFrame:",
                   CGRectMake(m, 36, cw, 13));
    V1(verLbl, "setText:", nsstr("v2.4 cracked \xe2\x80\xa2 all unlocked"));
    V1(verLbl, "setTextColor:", rgba(0.38, 0.38, 0.42, 1.0));
    V1(verLbl, "setFont:", font_reg(9.5));
    V1(g_panel, "addSubview:", verLbl);

    /* separator */
    id sep = MR(M0(C("UIView"), "alloc"), "initWithFrame:",
                CGRectMake(m, 54, cw, 0.5));
    V1(sep, "setBackgroundColor:", rgba(0.16, 0.16, 0.20, 1.0));
    V1(g_panel, "addSubview:", sep);

    /* ---- module cards ---- */
    double cy = 64.0, ch = 54.0, gap = 6.0;

    /* 1) Win Round */
    make_card(g_panel, m, cy, cw, ch,
              "\xf0\x9f\x8f\x86",   /* 🏆 */
              "WIN ROUND",
              "Trigger round victory");
    g_winBtn = make_btn(g_panel, m, cy, cw, ch,
                        "\xe2\x96\xb6", true); /* ▶ */
    ((void(*)(id,SEL,id,SEL,uint64_t))_msg)(
        g_winBtn, S("addTarget:action:forControlEvents:"),
        g_handler, S("winTapped:"), (uint64_t)64);
    cy += ch + gap;

    /* 2) Noclip */
    make_card(g_panel, m, cy, cw, ch,
              "\xf0\x9f\x91\xbb",   /* 👻 */
              "NOCLIP",
              "Fly through walls");
    g_noclipBtn = make_btn(g_panel, m, cy, cw, ch,
                           "\xe2\x97\x8b", false); /* ○ */
    ((void(*)(id,SEL,id,SEL,uint64_t))_msg)(
        g_noclipBtn, S("addTarget:action:forControlEvents:"),
        g_handler, S("noclipTapped:"), (uint64_t)64);
    cy += ch + gap;

    /* 3) Auto Win */
    make_card(g_panel, m, cy, cw, ch,
              "\xe2\x9a\xa1",        /* ⚡ */
              "AUTO WIN",
              "Win every round automatically");
    g_autowinBtn = make_btn(g_panel, m, cy, cw, ch,
                            "\xe2\x97\x8b", false); /* ○ */
    ((void(*)(id,SEL,id,SEL,uint64_t))_msg)(
        g_autowinBtn, S("addTarget:action:forControlEvents:"),
        g_handler, S("autowinTapped:"), (uint64_t)64);
    cy += ch + gap;

    /* ---- status ---- */
    g_statusLbl = MR(M0(C("UILabel"), "alloc"), "initWithFrame:",
                     CGRectMake(m, ph - 30, cw, 14));
    V1(g_statusLbl, "setFont:", font_reg(9.5));
    VI(g_statusLbl, "setTextAlignment:", 1);
    V1(g_panel, "addSubview:", g_statusLbl);

    /* ---- show window (NOT key — game keeps key status) ---- */
    VB(g_window, "setHidden:", false);

    update_status_label();
}

/* ===== OBJC RUNTIME RESOLUTION ===== */
static int resolve_objc(void) {
    void *rt = dlopen("/usr/lib/libobjc.A.dylib", RTLD_NOW);
    if (!rt) rt = RTLD_DEFAULT;
    _msg       = dlsym(rt, "objc_msgSend");
    _cls       = dlsym(rt, "objc_getClass");
    _sel       = dlsym(rt, "sel_registerName");
    _allocPair = dlsym(rt, "objc_allocateClassPair");
    _addMethod = dlsym(rt, "class_addMethod");
    _regPair   = dlsym(rt, "objc_registerClassPair");
    return (_msg && _cls && _sel && _allocPair && _addMethod && _regPair) ? 0 : -1;
}

/* ===== BACKGROUND THREAD ===== */
static void *eternal_thread(void *arg) {
    (void)arg;

    /* wait for app to fully launch — UIKit, run loop, everything */
    usleep(5000000); /* 5 seconds */

    /* resolve ObjC runtime */
    if (resolve_objc()) return NULL;

    /* register EternalRootView (UIView + passthrough hitTest) */
    Class rvCls = _allocPair(C("UIView"), "EternalRootView", 0);
    if (!rvCls) return NULL;
    _addMethod(rvCls, S("hitTest:withEvent:"),
               (IMP)hitTest_passthrough, "@@:{CGPoint=dd}@");
    _regPair(rvCls);

    /* register EternalHandler (NSObject + UI callbacks) */
    Class hCls = _allocPair(C("NSObject"), "EternalHandler", 0);
    if (!hCls) return NULL;
    _addMethod(hCls, S("fabTapped:"),     (IMP)fab_tapped,            "v@:@");
    _addMethod(hCls, S("winTapped:"),     (IMP)win_tapped,            "v@:@");
    _addMethod(hCls, S("noclipTapped:"),  (IMP)noclip_tapped,         "v@:@");
    _addMethod(hCls, S("autowinTapped:"), (IMP)autowin_tapped,        "v@:@");
    _addMethod(hCls, S("resetWin"),       (IMP)reset_win,             "v@:");
    _addMethod(hCls, S("updateStatus"),   (IMP)update_status_method,  "v@:");
    _addMethod(hCls, S("buildUI"),        (IMP)build_ui,              "v@:");
    _regPair(hCls);

    /* create handler instance */
    g_handler = M0(M0((id)hCls, "alloc"), "init");
    if (!g_handler) return NULL;

    /* dispatch UI build to main thread */
    ((msgV3_t)_msg)(g_handler,
        S("performSelectorOnMainThread:withObject:waitUntilDone:"),
        (id)S("buildUI"), NULL, false);

    /* resolve IL2CPP (retries up to 30 seconds) */
    int rc = -1;
    for (int i = 0; i < 6 && rc; i++) {
        usleep(5000000);
        rc = resolve_il2cpp();
    }
    g_eternal_ready = (rc == 0);

    /* update status on main thread */
    ((msgV3_t)_msg)(g_handler,
        S("performSelectorOnMainThread:withObject:waitUntilDone:"),
        (id)S("updateStatus"), NULL, false);

    /* poll for auto-win */
    while (1) {
        usleep(50000); /* 50ms */
        if (g_eternal_autowin && m_ApplyRoundOut)
            do_autowin();
    }
    return NULL;
}

/* ===== CONSTRUCTOR — only starts the background thread ===== */
__attribute__((constructor))
static void eternal_init(void) {
    pthread_t tid;
    pthread_create(&tid, NULL, eternal_thread, NULL);
}
