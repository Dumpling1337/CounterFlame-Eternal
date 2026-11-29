/*
 * eternal.c — Eternal mod for CounterFlame
 *
 * Features:
 *   1. Auto-Win: triggers round win via IL2CPP runtime
 *   2. Noclip/Fly: toggles game's built-in noclip via IL2CPP
 *   3. Native iOS overlay panel (bypasses kurian's static ImGui)
 *
 * Compiled: clang -target arm64-apple-ios15.0 -shared -O2
 *           -fuse-ld=lld -undefined dynamic_lookup -nostdlib
 */

/* ===== TYPES ===== */
typedef unsigned long size_t;
typedef int int32_t;
typedef unsigned int uint32_t;
typedef unsigned long long uint64_t;
typedef long long int64_t;
typedef long intptr_t;
typedef unsigned long uintptr_t;
typedef int kern_return_t;
typedef _Bool bool;
#define true 1
#define false 0
#define NULL ((void*)0)
#define RTLD_DEFAULT ((void*)-2)
#define RTLD_NOW 2

/* ===== EXTERNALS ===== */
extern void *dlsym(void *handle, const char *symbol);
extern void *dlopen(const char *path, int mode);
extern int usleep(unsigned int usec);
extern size_t strlen(const char *s);
extern int strcmp(const char *a, const char *b);
extern void *memset(void *s, int c, size_t n);

typedef void *pthread_t;
typedef void *pthread_attr_t;
extern int pthread_create(pthread_t *, const pthread_attr_t *,
                          void *(*)(void *), void *);

/* ===== ObjC RUNTIME TYPES ===== */
typedef void *id;
typedef void *Class;
typedef void *SEL;
typedef void *IMP;
typedef bool BOOL_OC;

/* objc runtime — resolved via dlsym */
static id    (*_msg)(id, SEL, ...)                           = NULL;
static Class (*_cls)(const char *)                           = NULL;
static SEL   (*_sel)(const char *)                           = NULL;
static Class (*_allocPair)(Class, const char *, size_t)      = NULL;
static bool  (*_addMethod)(Class, SEL, IMP, const char *)    = NULL;
static void  (*_regPair)(Class)                              = NULL;

/* CGRect for arm64 — passed/returned in registers */
typedef struct { double x, y; } CGPoint;
typedef struct { double w, h; } CGSize;
typedef struct { CGPoint o; CGSize s; } CGRect;

static CGRect CGRectMake(double x, double y, double w, double h) {
    CGRect r; r.o.x = x; r.o.y = y; r.s.w = w; r.s.h = h; return r;
}

/* typed casts for objc_msgSend */
typedef id   (*msg0_t)(id, SEL);
typedef id   (*msg1_t)(id, SEL, void*);
typedef id   (*msgI_t)(id, SEL, int64_t);
typedef id   (*msgR_t)(id, SEL, CGRect);
typedef id   (*msg4D_t)(id, SEL, double, double, double, double);
typedef id   (*msg1I_t)(id, SEL, void*, uint64_t);
typedef void (*msgV0_t)(id, SEL);
typedef void (*msgV1_t)(id, SEL, void*);
typedef void (*msgVB_t)(id, SEL, bool);
typedef void (*msgVD_t)(id, SEL, double);
typedef void (*msgVI_t)(id, SEL, int64_t);
typedef void (*msgVR_t)(id, SEL, CGRect);
typedef void (*msgV3_t)(id, SEL, id, id, bool);

/* quick call macros */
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

/* ===== IL2CPP TYPES ===== */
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

static il2cpp_domain_get_t                  fn_domain_get;
static il2cpp_domain_get_assemblies_t       fn_domain_get_assemblies;
static il2cpp_assembly_get_image_t          fn_assembly_get_image;
static il2cpp_class_from_name_t             fn_class_from_name;
static il2cpp_class_get_method_from_name_t  fn_class_get_method;
static il2cpp_runtime_invoke_t              fn_runtime_invoke;

/* resolved game methods */
static Il2CppMethodInfo *m_SetNoclip     = NULL;
static Il2CppMethodInfo *m_ApplyRoundOut = NULL;
static Il2CppMethodInfo *m_AfterWin      = NULL;

/* ===== EXPORTED FEATURE STATE ===== */
volatile int   g_eternal_autowin  __attribute__((visibility("default"))) = 0;
volatile int   g_eternal_noclip   __attribute__((visibility("default"))) = 0;
volatile float g_eternal_flyspeed __attribute__((visibility("default"))) = 5.0f;
volatile int   g_eternal_ready    __attribute__((visibility("default"))) = 0;

/* ===== UI STATE ===== */
static id g_panel     = NULL;
static id g_fabBtn    = NULL;
static id g_handler   = NULL;
static id g_winBtn    = NULL;
static id g_noclipBtn = NULL;
static id g_statusLbl = NULL;
static bool g_panel_visible = false;

/* forward decl */
static void update_status_label(void);

/* ===== HELPERS ===== */
static id nsstr(const char *s) {
    return ((msg1_t)_msg)(C("NSString"), S("stringWithUTF8String:"), (void*)s);
}
static id rgba(double r, double g, double b, double a) {
    return ((msg4D_t)_msg)(C("UIColor"), S("colorWithRed:green:blue:alpha:"), r, g, b, a);
}
static id font_bold(double sz) {
    return ((id(*)(id,SEL,double,double))_msg)(C("UIFont"), S("systemFontOfSize:weight:"), sz, 0.4);
}
static id font_med(double sz) {
    return ((id(*)(id,SEL,double,double))_msg)(C("UIFont"), S("systemFontOfSize:weight:"), sz, 0.23);
}

/* ===== IL2CPP RESOLUTION ===== */
static int resolve_il2cpp(void) {
    void *uf = dlopen("@executable_path/Frameworks/UnityFramework.framework/UnityFramework", RTLD_NOW);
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
        Il2CppImage *img = fn_assembly_get_image(asms[a]);
        if (!img) continue;
        for (int n = 0; ns[n]; n++) {
            if (!kCheat) kCheat = fn_class_from_name(img, ns[n], "CheatCommands");
            if (!kMatch) kMatch = fn_class_from_name(img, ns[n], "MatchStateMachine");
        }
    }

    if (kCheat) m_SetNoclip = fn_class_get_method(kCheat, "SetNoclip", 1);
    if (kMatch) {
        m_ApplyRoundOut = fn_class_get_method(kMatch, "ApplyRoundOutcome", 0);
        if (!m_ApplyRoundOut) m_ApplyRoundOut = fn_class_get_method(kMatch, "ApplyRoundOutcome", -1);
        m_AfterWin = fn_class_get_method(kMatch, "AfterWin", 0);
        if (!m_AfterWin) m_AfterWin = fn_class_get_method(kMatch, "AfterWin", -1);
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

/* ===== UI HANDLERS (registered as ObjC methods) ===== */
static void fab_tapped(id self, SEL cmd, id sender) {
    (void)self; (void)cmd; (void)sender;
    g_panel_visible = !g_panel_visible;
    VB(g_panel, "setHidden:", !g_panel_visible);
    id t = g_panel_visible ? nsstr("\xe2\x9c\x95") : nsstr("\xe2\x9a\xa1");
    ((msg1I_t)_msg)(g_fabBtn, S("setTitle:forState:"), t, 0);
}

static void win_tapped(id self, SEL cmd, id sender) {
    (void)self; (void)cmd; (void)sender;
    g_eternal_autowin = 1;
    do_autowin();
    g_eternal_autowin = 0;
    V1(g_winBtn, "setBackgroundColor:", rgba(0.2, 0.85, 0.4, 1.0));
    /* reset color after 0.4s */
    ((void(*)(id,SEL,id,id,double))_msg)(
        g_handler, S("performSelector:withObject:afterDelay:"),
        (id)S("resetWin"), NULL, 0.4);
}

static void noclip_tapped(id self, SEL cmd, id sender) {
    (void)self; (void)cmd; (void)sender;
    g_eternal_noclip = !g_eternal_noclip;
    do_noclip(g_eternal_noclip);
    if (g_eternal_noclip) {
        V1(g_noclipBtn, "setBackgroundColor:", rgba(0.545, 0.361, 0.965, 1.0));
        ((msg1I_t)_msg)(g_noclipBtn, S("setTitle:forState:"),
                        nsstr("\xf0\x9f\x91\xbb  NOCLIP: ON"), 0);
    } else {
        V1(g_noclipBtn, "setBackgroundColor:", rgba(0.22, 0.22, 0.26, 1.0));
        ((msg1I_t)_msg)(g_noclipBtn, S("setTitle:forState:"),
                        nsstr("\xf0\x9f\x91\xbb  NOCLIP: OFF"), 0);
    }
}

static void reset_win(id self, SEL cmd) {
    (void)self; (void)cmd;
    if (g_winBtn) V1(g_winBtn, "setBackgroundColor:", rgba(0.545, 0.361, 0.965, 1.0));
}

static void update_status_method(id self, SEL cmd) {
    (void)self; (void)cmd;
    update_status_label();
}

/* ===== BUILD UI (called on main thread) ===== */
static void build_ui(id self, SEL cmd) {
    (void)self; (void)cmd;

    id screen = M0(C("UIScreen"), "mainScreen");
    CGRect sb = ((CGRect(*)(id,SEL))_msg)(screen, S("bounds"));
    double sw = sb.s.w, sh = sb.s.h;

    /* window */
    id win = MR(M0(C("UIWindow"), "alloc"), "initWithFrame:", sb);
    VD(win, "setWindowLevel:", 10000000.0);
    V1(win, "setBackgroundColor:", rgba(0,0,0,0));
    VB(win, "setUserInteractionEnabled:", true);

    id vc = M0(M0(C("UIViewController"), "alloc"), "init");
    V1(win, "setRootViewController:", vc);
    id root = M0(vc, "view");
    V1(root, "setBackgroundColor:", rgba(0,0,0,0));
    VB(root, "setUserInteractionEnabled:", true);

    /* FAB button */
    double fabSz = 50.0, fabX = sw - 66.0, fabY = sh * 0.38;
    g_fabBtn = MI(C("UIButton"), "buttonWithType:", 0);
    ((msgVR_t)_msg)(g_fabBtn, S("setFrame:"), CGRectMake(fabX, fabY, fabSz, fabSz));
    V1(g_fabBtn, "setBackgroundColor:", rgba(0.545, 0.361, 0.965, 1.0));
    ((msg1I_t)_msg)(g_fabBtn, S("setTitle:forState:"), nsstr("\xe2\x9a\xa1"), 0);
    ((msg1I_t)_msg)(g_fabBtn, S("setTitleColor:forState:"), rgba(1,1,1,1), 0);
    V1(M0(g_fabBtn, "titleLabel"), "setFont:", font_bold(22.0));
    id fl = M0(g_fabBtn, "layer");
    VD(fl, "setCornerRadius:", 25.0);
    VB(g_fabBtn, "setClipsToBounds:", true);
    VD(fl, "setShadowOpacity:", 0.6);
    VD(fl, "setShadowRadius:", 10.0);
    ((void(*)(id,SEL,id,SEL,uint64_t))_msg)(
        g_fabBtn, S("addTarget:action:forControlEvents:"),
        g_handler, S("fabTapped:"), (uint64_t)64);
    V1(root, "addSubview:", g_fabBtn);

    /* panel */
    double pw = 210.0, ph = 270.0;
    double px = sw - pw - 16.0;
    double py = fabY - ph - 10.0;
    if (py < 50.0) py = fabY + fabSz + 10.0;

    g_panel = MR(M0(C("UIView"), "alloc"), "initWithFrame:", CGRectMake(px, py, pw, ph));
    V1(g_panel, "setBackgroundColor:", rgba(0.09, 0.09, 0.12, 0.94));
    VB(g_panel, "setHidden:", true);
    id pl = M0(g_panel, "layer");
    VD(pl, "setCornerRadius:", 20.0);
    VB(g_panel, "setClipsToBounds:", true);
    VD(pl, "setBorderWidth:", 1.0);
    V1(pl, "setBorderColor:", M0(rgba(0.545, 0.361, 0.965, 0.35), "CGColor"));
    V1(root, "addSubview:", g_panel);

    double m = 18.0, bw = pw - m * 2, bh = 48.0;

    /* title */
    id tl = MR(M0(C("UILabel"), "alloc"), "initWithFrame:", CGRectMake(0,14,pw,28));
    V1(tl, "setText:", nsstr("ETERNAL"));
    V1(tl, "setTextColor:", rgba(0.545, 0.361, 0.965, 1.0));
    V1(tl, "setFont:", font_bold(20.0));
    VI(tl, "setTextAlignment:", 1);
    V1(g_panel, "addSubview:", tl);

    id sl = MR(M0(C("UILabel"), "alloc"), "initWithFrame:", CGRectMake(0,40,pw,14));
    V1(sl, "setText:", nsstr("CounterFlame Mod"));
    V1(sl, "setTextColor:", rgba(0.55, 0.55, 0.58, 1.0));
    V1(sl, "setFont:", font_med(10.0));
    VI(sl, "setTextAlignment:", 1);
    V1(g_panel, "addSubview:", sl);

    /* Win Round button */
    g_winBtn = MI(C("UIButton"), "buttonWithType:", 0);
    ((msgVR_t)_msg)(g_winBtn, S("setFrame:"), CGRectMake(m, 68, bw, bh));
    V1(g_winBtn, "setBackgroundColor:", rgba(0.545, 0.361, 0.965, 1.0));
    ((msg1I_t)_msg)(g_winBtn, S("setTitle:forState:"),
                    nsstr("\xf0\x9f\x8f\x86  WIN ROUND"), 0);
    ((msg1I_t)_msg)(g_winBtn, S("setTitleColor:forState:"), rgba(1,1,1,1), 0);
    V1(M0(g_winBtn, "titleLabel"), "setFont:", font_bold(15.0));
    id wl = M0(g_winBtn, "layer");
    VD(wl, "setCornerRadius:", 12.0);
    VB(g_winBtn, "setClipsToBounds:", true);
    ((void(*)(id,SEL,id,SEL,uint64_t))_msg)(
        g_winBtn, S("addTarget:action:forControlEvents:"),
        g_handler, S("winTapped:"), (uint64_t)64);
    V1(g_panel, "addSubview:", g_winBtn);

    /* Noclip button */
    g_noclipBtn = MI(C("UIButton"), "buttonWithType:", 0);
    ((msgVR_t)_msg)(g_noclipBtn, S("setFrame:"), CGRectMake(m, 128, bw, bh));
    V1(g_noclipBtn, "setBackgroundColor:", rgba(0.22, 0.22, 0.26, 1.0));
    ((msg1I_t)_msg)(g_noclipBtn, S("setTitle:forState:"),
                    nsstr("\xf0\x9f\x91\xbb  NOCLIP: OFF"), 0);
    ((msg1I_t)_msg)(g_noclipBtn, S("setTitleColor:forState:"), rgba(1,1,1,1), 0);
    V1(M0(g_noclipBtn, "titleLabel"), "setFont:", font_bold(15.0));
    id nl = M0(g_noclipBtn, "layer");
    VD(nl, "setCornerRadius:", 12.0);
    VB(g_noclipBtn, "setClipsToBounds:", true);
    ((void(*)(id,SEL,id,SEL,uint64_t))_msg)(
        g_noclipBtn, S("addTarget:action:forControlEvents:"),
        g_handler, S("noclipTapped:"), (uint64_t)64);
    V1(g_panel, "addSubview:", g_noclipBtn);

    /* status label */
    g_statusLbl = MR(M0(C("UILabel"), "alloc"), "initWithFrame:", CGRectMake(m, 192, bw, 36));
    V1(g_statusLbl, "setTextColor:", rgba(0.5, 0.5, 0.52, 1.0));
    V1(g_statusLbl, "setFont:", font_med(10.5));
    VI(g_statusLbl, "setTextAlignment:", 1);
    VI(g_statusLbl, "setNumberOfLines:", 2);
    V1(g_panel, "addSubview:", g_statusLbl);

    /* credit */
    id cl = MR(M0(C("UILabel"), "alloc"), "initWithFrame:", CGRectMake(0, ph-26, pw, 14));
    V1(cl, "setText:", nsstr("cracked \xe2\x80\xa2 all unlocked"));
    V1(cl, "setTextColor:", rgba(0.35, 0.35, 0.38, 1.0));
    V1(cl, "setFont:", font_med(9.0));
    VI(cl, "setTextAlignment:", 1);
    V1(g_panel, "addSubview:", cl);

    V0(win, "makeKeyAndVisible");
    update_status_label();
}

/* ===== STATUS LABEL UPDATE ===== */
static void update_status_label(void) {
    if (!g_statusLbl || !_msg) return;
    const char *s = g_eternal_ready
        ? "\xe2\x9c\x85 IL2CPP linked\nAll features ready"
        : "\xe2\x8f\xb3 Connecting to game...";
    V1(g_statusLbl, "setText:", nsstr(s));
}

/* ===== BACKGROUND THREAD ===== */
static void *eternal_thread(void *arg) {
    (void)arg;
    int rc = -1;
    for (int i = 0; i < 6 && rc; i++) { usleep(5000000); rc = resolve_il2cpp(); }
    g_eternal_ready = (rc == 0);

    /* update UI on main thread */
    if (_msg && g_handler)
        ((msgV3_t)_msg)(g_handler,
            S("performSelectorOnMainThread:withObject:waitUntilDone:"),
            (id)S("updateStatus"), NULL, false);

    /* poll */
    while (1) {
        usleep(50000);
        if (g_eternal_autowin && m_ApplyRoundOut) { do_autowin(); g_eternal_autowin = 0; }
    }
    return NULL;
}

/* ===== ObjC RUNTIME INIT ===== */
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

/* ===== CONSTRUCTOR ===== */
__attribute__((constructor))
static void eternal_init(void) {
    if (resolve_objc()) return;

    /* register EternalHandler class */
    Class hcls = _allocPair(C("NSObject"), "EternalHandler", 0);
    if (!hcls) return;
    _addMethod(hcls, S("fabTapped:"),    (IMP)fab_tapped,            "v@:@");
    _addMethod(hcls, S("winTapped:"),    (IMP)win_tapped,            "v@:@");
    _addMethod(hcls, S("noclipTapped:"), (IMP)noclip_tapped,         "v@:@");
    _addMethod(hcls, S("resetWin"),      (IMP)reset_win,             "v@:");
    _addMethod(hcls, S("updateStatus"),  (IMP)update_status_method,  "v@:");
    _addMethod(hcls, S("buildUI"),       (IMP)build_ui,              "v@:");
    _regPair(hcls);

    g_handler = M0(M0((id)hcls, "alloc"), "init");
    if (!g_handler) return;

    /* build UI on main thread (delayed to let app finish launching) */
    ((void(*)(id,SEL,id,id,double))_msg)(
        g_handler, S("performSelector:withObject:afterDelay:"),
        (id)S("buildUI"), NULL, 3.0);

    /* start feature thread */
    pthread_t tid;
    pthread_create(&tid, NULL, eternal_thread, NULL);
}
