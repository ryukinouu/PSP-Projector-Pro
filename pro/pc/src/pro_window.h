/* Part of PSP-Projector Pro. Copyright (C) 2026 Mahir Hassan. All rights reserved.
 * Not covered by the licence of the files outside this folder. */
/*
 * The Pro version's part of the window: the "Upscaled" and "Pixel art"
 * pictures and frame generation, as the window (app.cpp) sees them.
 *
 * app.cpp includes this once, in the middle of its own code: everything here
 * works on the window's state (`g`) and with its helpers, and the window
 * calls the functions below where the Pro version has something to do.
 */

/* Frame generation shows a frame about this much later (one picture goes
   before it, and it waits for the screen): the sound is held back as long. */
const int kFrameGenSoundMs = 25;

/* Raven Suite Pro (pro.h): the Direct3D picture, used while one of its
   features is on, and frame generation's timing. */
struct ProWindow {
    Pro pro;
    std::unique_ptr<Gfx> gfx;
    bool gfx_dirty = false;     /* the newest frame is not in it yet        */
    bool gfx_off = false;       /* it does not work on this PC              */
    int gfx_lost = 0;           /* times in a row it had to be made again   */
    FramePacer pacer;
    Ticker ticker;
    FrameLook look = {};
    bool have_look = false;
    uint64_t made_seen = 0;     /* for "pictures made a second"             */
    DWORD made_at = 0;
    float made_rate = 0;
};

ProWindow gp;

/* ---- which picture, drawn by what --------------------------------------------------- */

/* The picture the settings ask for, as far as this PC may show it. */
Filter picture_filter()
{
    if (gp.pro.upscaling && g.cfg.upscale == 1)
        return Filter::Upscaled;
    if (gp.pro.upscaling && g.cfg.upscale == 2)
        return Filter::PixelArt;
    return g.cfg.sharp ? Filter::Sharp : Filter::Smooth;
}

bool frame_gen_on()
{
    return gp.pro.frame_generation && g.cfg.frame_gen && !gp.gfx_off;
}

/* True while the Direct3D picture draws the window. Without a Pro feature
   in use, the window is drawn exactly as it always was. */
bool want_gfx()
{
    Filter f = picture_filter();
    return !gp.gfx_off && (frame_gen_on() || f == Filter::Upscaled || f == Filter::PixelArt);
}

/* How much longer the sound is held back. */
int pro_sound_ms()
{
    return frame_gen_on() ? kFrameGenSoundMs : 0;
}

/* After a change of the settings, or of what Pro allows on this PC. */
void pro_apply()
{
    const bool gen = frame_gen_on();
    if (gen && !gp.ticker.running())
        gp.ticker.start(g.hwnd, WM_APP_TICK);
    else if (!gen && gp.ticker.running())
        gp.ticker.stop();
    if (gp.gfx != nullptr)
        gp.gfx->set_motion(gen);
    gp.pacer.reset();
    gp.have_look = false;
    gp.made_seen = 0;
    gp.made_rate = 0;
}

/* The controls were drawn on the Direct3D picture: no longer. */
void pro_drop_ui()
{
    if (gp.gfx != nullptr)
        gp.gfx->drop_ui();          /* g.rt was its */
}

void drop_gfx()
{
    discard_target();
    gp.gfx.reset();
    gp.gfx_dirty = true;
}

/* The Direct3D picture cannot be used on this PC: the plain one from now on. */
void gfx_failed(const std::string& why)
{
    log("gfx: given up: %s", why.c_str());
    drop_gfx();
    gp.gfx_off = true;
    apply_picture();
    g.toast = L"This PC's graphics cannot draw that picture: the plain one is shown";
    g.toast_until = GetTickCount() + 6000;
}

/* Before the window looks for what it draws on: the other way of drawing
   from now on, if that changed. */
void pro_choose_target()
{
    if ((gp.gfx != nullptr) != want_gfx())
        drop_gfx();
}

/* What the controls are drawn on while the Direct3D picture draws the
   window; null while the plain picture does. */
ID2D1RenderTarget* pro_target()
{
    while (want_gfx()) {
        if (gp.gfx == nullptr) {
            std::string why;
            gp.gfx = Gfx::create(false, &why);
            if (gp.gfx != nullptr && !gp.gfx->attach(g.hwnd, g.cw, g.ch)) {
                why = "no picture for the window";
                gp.gfx.reset();
            }
            if (gp.gfx == nullptr) {
                gfx_failed(why);
                continue;
            }
            gp.gfx->set_motion(frame_gen_on());
            gp.gfx_dirty = true;
            gp.have_look = false;
            gp.pacer.reset();
        }
        ID2D1RenderTarget* rt = gp.gfx->ui(g.d2d);
        if (rt != nullptr)
            return rt;
        gfx_failed("nothing to draw the controls on");
    }
    return nullptr;
}

/* The window has another size. False while the plain picture draws it. */
bool pro_resized()
{
    if (gp.gfx == nullptr)
        return false;
    discard_target();               /* the controls were drawn on the old size's picture */
    if (!gp.gfx->resize(g.cw, g.ch))
        drop_gfx();
    return true;
}

/* Give the Direct3D picture the newest frame, and frame generation its turn. */
void feed_gfx()
{
    if (gp.gfx == nullptr || !gp.gfx_dirty || g.frame.empty() || g.fw <= 0)
        return;
    gp.gfx_dirty = false;
    const bool gen = frame_gen_on();
    bool follows = false;
    if (gen) {
        /* A cut to another scene has nothing in between. */
        FrameLook look = frame_look(g.frame.data(), g.fw, g.fh);
        follows = gp.have_look && frames_follow(gp.look, look);
        gp.look = look;
        gp.have_look = true;
    }
    gp.gfx->push_frame(g.frame.data(), g.fw, g.fh, follows);
    if (gen)
        gp.pacer.on_frame(g.frame_psp_us, gp.gfx->can_interpolate());
}

void draw_picture_gfx(float opacity, const float behind[3])
{
    feed_gfx();
    D2D1_RECT_F dst = picture_rect();
    Gfx::Picture p;
    p.x = dst.left;
    p.y = dst.top;
    p.w = dst.right - dst.left;
    p.h = dst.bottom - dst.top;
    p.filter = picture_filter();
    p.opacity = opacity;
    p.behind[0] = behind[0];
    p.behind[1] = behind[1];
    p.behind[2] = behind[2];
    p.t = frame_gen_on() && streaming() ? gp.pacer.t() : 1.0f;
    gp.gfx->draw(p);
}

#ifdef PPJ_PRO_UNLOCKED
/* Test builds started with --log: two pictures of the window, one after the
   other, as files in the temporary folder (what was drawn, not the screen). */
void test_picture()
{
    static int count = 0;
    if (!log_enabled() || !streaming())
        return;
    count++;
    if (count != 240 && count != 241)
        return;
    std::vector<uint32_t> px;
    wchar_t dir[MAX_PATH];
    if (!gp.gfx->read(&px) || GetTempPathW(MAX_PATH, dir) == 0)
        return;
    std::vector<uint8_t> png = png_encode(px.data(), gp.gfx->width(), gp.gfx->height());
    std::wstring path = std::wstring(dir) + (count == 240 ? L"psp-projector-window-a.png" : L"psp-projector-window-b.png");
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD put = 0;
    if (f != INVALID_HANDLE_VALUE) {
        WriteFile(f, png.data(), (DWORD)png.size(), &put, nullptr);
        CloseHandle(f);
    }
    log("test: picture %d saved, t=%.2f", count, (double)gp.pacer.t());
}
#endif

/* The picture by Direct3D, before the rest is drawn over it as always.
   False while the plain picture draws the window. */
bool pro_begin_picture(const D2D1_COLOR_F& black, float opacity)
{
    if (gp.gfx == nullptr)
        return false;
    const float behind[3] = { black.r, black.g, black.b };
    gp.gfx->begin(behind);
    if (g.fw > 0)
        draw_picture_gfx(opacity, behind);
    return true;
}

/* After the rest was drawn (`ok`: without an error): onto the screen.
   False if the window has to be drawn once more. */
bool pro_end_picture(bool ok)
{
#ifdef PPJ_PRO_UNLOCKED
    test_picture();
#endif
    if (ok && gp.gfx->present()) {
        gp.gfx_lost = 0;
        return true;
    }
    if (++gp.gfx_lost >= 3)
        gfx_failed("the graphics device was lost again and again");
    else
        drop_gfx();                 /* the graphics driver restarted: once more */
    InvalidateRect(g.hwnd, nullptr, FALSE);
    return false;
}

/* ---- frames and ticks ---------------------------------------------------------------- */

/* A new frame came. True if frame generation shows it by itself, when the
   screen takes its next picture. */
bool pro_new_frame()
{
    gp.gfx_dirty = true;
    if (gp.gfx != nullptr && gp.ticker.running() && streaming()) {
        feed_gfx();
        return true;
    }
    return false;
}

/* The ticker's message (ticker.h). */
void pro_tick(HWND hwnd)
{
    gp.ticker.taken();
    if (gp.gfx != nullptr && streaming() && gp.pacer.tick()) {
        InvalidateRect(hwnd, nullptr, FALSE);
        UpdateWindow(hwnd);         /* now: this picture has one refresh of the screen */
    }
}

/* Another stream: its first frame follows nothing. */
void pro_new_stream()
{
    gp.pacer.reset();
    gp.have_look = false;
}

/* Twice a second: how many pictures were made. */
void pro_poll(DWORD now)
{
    if (!gp.ticker.running())
        return;
    uint64_t made = gp.pacer.made();
    if (gp.made_at != 0 && made >= gp.made_seen && now != gp.made_at)
        gp.made_rate = (float)(made - gp.made_seen) * 1000.0f / (float)(now - gp.made_at);
    gp.made_seen = made;
    gp.made_at = now;
    static int quiet = 0;
    if (log_enabled() && ++quiet % 4 == 0)
        log("framegen: %.0f pictures a second made in between, %llu left out, steps %d, %s",
            (double)gp.made_rate, (unsigned long long)gp.pacer.skipped(), gp.pacer.steps(),
            gp.ticker.with_screen() ? "with the screen" : "own clock");
}

/* The statistics' line of the Direct3D picture. */
void pro_stats(std::wstring* t)
{
    if (gp.gfx == nullptr)
        return;
    Filter f = picture_filter();
    *t += fmt(L"window   Direct3D   %ls", f == Filter::Upscaled ? L"upscaled" : f == Filter::PixelArt ? L"pixel art"
                                          : f == Filter::Sharp ? L"sharp" : L"smooth");
    if (frame_gen_on())
        *t += fmt(L"   %.0f pictures a second made in between%ls   left out %llu", gp.made_rate,
                  gp.ticker.with_screen() ? L"" : L" (own clock)", (unsigned long long)gp.pacer.skipped());
    *t += L"\n";
}

/* ---- the entitlement, the menu and its choices ------------------------------------------ */

/* When the app starts. */
void pro_start()
{
    gp.pro = pro_check();
}

/* The window is closing: no more ticks. */
void pro_closing()
{
    gp.ticker.stop();
}

/* When the window is gone. */
void pro_end()
{
    gp.ticker.stop();
    drop_gfx();
}

/* Pro may have come or gone since it was last looked for. */
void pro_look_again()
{
    Pro now = pro_check();
    if (now != gp.pro) {
        gp.pro = now;
        apply_picture();
    }
}

/*
 * A Pro feature was asked for. Looks again (the entitlement may be minutes
 * old) and says what to do when this PC has none.
 */
bool pro_allows(bool Pro::*feature, const wchar_t* what)
{
    pro_look_again();
    if (gp.pro.*feature)
        return true;
    std::wstring text = std::wstring(what) +
        L" is part of Raven Suite Pro, the thank-you for people who support the project.\n\n";
    if (gp.pro.expired)
        text += L"Raven Suite has not been able to check this PC's licence key for 30 days, so Pro is paused. "
                L"Open Raven Suite once while the PC is online, then choose this again.";
    else if (gp.pro.found)
        text += L"Raven Suite's Pro on this PC could not be confirmed. Open Raven Suite, look at its Pro page, "
                L"then choose this again.";
    else
        text += L"Supporters switch it on in Raven Suite, the app that installs PSP-Projector: open its Pro page "
                L"and enter the key. PSP-Projector then finds it by itself.\n\nMore at raven-suite.com";
    MessageBoxW(g.hwnd, text.c_str(), L"Raven Suite Pro", MB_OK | MB_ICONINFORMATION);
    return false;
}

/* True while neither of the Pro pictures is the one shown: "Sharp pixels"
   or "Smooth" has the menu's mark. */
bool pro_plain_picture()
{
    Filter f = picture_filter();
    return f == Filter::Sharp || f == Filter::Smooth;
}

/* "Sharp pixels" or "Smooth" was chosen. */
void pro_plain_chosen()
{
    g.cfg.upscale = 0;
}

/* The Scaling menu's Pro pictures. */
void pro_scaling_rows(HMENU scale)
{
    const Filter filter = picture_filter();
    menu_item(scale, ID_SCALE_UPSCALED,
              gp.pro.upscaling ? L"Upscaled  (finer edges; for 3D games)" : L"Upscaled  (Pro)",
              filter == Filter::Upscaled);
    menu_item(scale, ID_SCALE_PIXELART,
              gp.pro.upscaling ? L"Pixel art  (rounded pixels; for 2D games)" : L"Pixel art  (Pro)",
              filter == Filter::PixelArt);
}

/* The menu's row under Scaling. */
void pro_menu_rows(HMENU menu)
{
    menu_item(menu, ID_FRAMEGEN,
              gp.pro.frame_generation ? L"Frame generation  (60 pictures a second)" : L"Frame generation  (Pro)",
              frame_gen_on(), false);
}

/* One of the rows above was chosen. False if nothing changed. */
bool pro_command(int id)
{
    Settings& c = g.cfg;
    if (id == ID_FRAMEGEN) {
        if (!pro_allows(&Pro::frame_generation, L"Frame generation"))
            return false;
        c.frame_gen = !c.frame_gen;
        gp.gfx_off = false;
        apply_picture();
        if (c.frame_gen)
            show_toast(L"Frame generation on: pictures are made between the game's own");
        return true;
    }
    if (!pro_allows(&Pro::upscaling, id == ID_SCALE_UPSCALED ? L"The upscaled picture" : L"The pixel-art picture"))
        return false;
    c.upscale = id == ID_SCALE_UPSCALED ? 1 : 2;
    gp.gfx_off = false;             /* asked for again: tried again */
    apply_picture();
    return true;
}

/* What the About message says more. */
const wchar_t* pro_about()
{
    return L"\n\nThe \x201CUpscaled\x201D picture uses AMD FidelityFX Super Resolution 1 "
           L"(\x00A9 2021 Advanced Micro Devices, Inc., MIT licence).";
}
