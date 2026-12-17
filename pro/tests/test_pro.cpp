/* Part of PSP-Projector Pro. Copyright (C) 2026 Mahir Hassan. All rights reserved.
 * Not covered by the licence of the files outside this folder. */
/*
 * Host-side tests for the Pro version's core logic: Raven Suite Pro's
 * entitlement and frame generation's timing.
 *
 * Built with -fsanitize=address,undefined so memory errors fail the run.
 */
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "pspprojector_proto.h"
#include "core/ed25519.h"
#include "core/entitlement.h"
#include "core/pacing.h"
#include "core/util.h"

using namespace ppj;

static int g_fail;

#define CHECK(cond) do { \
    if (!(cond)) { \
        std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        g_fail++; \
    } \
} while (0)

static uint32_t g_seed = 987654321u;
static uint32_t rnd()
{
    g_seed = g_seed * 1664525u + 1013904223u;
    return g_seed >> 8;
}

/* ---- Raven Suite Pro: the entitlement --------------------------------------- */

static std::vector<uint8_t> unhex(const char* s)
{
    std::vector<uint8_t> out;
    auto nib = [](char c) { return c <= '9' ? c - '0' : (c | 32) - 'a' + 10; };
    for (; s[0] && s[1]; s += 2)
        out.push_back((uint8_t)(nib(s[0]) << 4 | nib(s[1])));
    return out;
}

static std::string hex_of(const uint8_t* p, size_t n)
{
    static const char d[] = "0123456789abcdef";
    std::string s;
    for (size_t i = 0; i < n; i++) {
        s += d[p[i] >> 4];
        s += d[p[i] & 15];
    }
    return s;
}

static void test_entitlement()
{
    /* A key made for these tests (the secret key of RFC 8032's first test). */
    const std::vector<uint8_t> pub = unhex("d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a");
    const std::string device = "62e10c51b6b992a5c34262b43a2dd77d";
    const int64_t issued = 1800000000, expires = 1802592000;
    uint8_t digest[64];

    /* Hashes. */
    sha256((const uint8_t*)"abc", 3, digest);
    CHECK(hex_of(digest, 32) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    {
        std::string a(119, 'a');        /* the padding spills into a second block */
        sha256((const uint8_t*)a.data(), a.size(), digest);
        CHECK(hex_of(digest, 32) == "31eba51c313a5c08226adf18d4a359cfdfd8d2e816b13f4af952f7ea6584dcfb");
    }
    sha256(nullptr, 0, digest);
    CHECK(hex_of(digest, 32) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    sha512((const uint8_t*)"abc", 3, digest);
    CHECK(hex_of(digest, 64) == "ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a"
                                "2192992a274fc1a836ba3c23a3feebbd454d4423643ce80e2a9ac94fa54ca49f");
    CHECK(device_id("11111111-2222-3333-4444-555555555555") == device);
    CHECK(device_id("11111111-2222-3333-4444-555555555555") == device_id("11111111-2222-3333-4444-555555555555"));
    CHECK(device_id("AbCdEf00-2222-3333-4444-555555555555") == device_id("abcdef00-2222-3333-4444-555555555555"));

    /* Signatures: RFC 8032's first test (an empty message), and a one-byte message. */
    {
        std::vector<uint8_t> sig = unhex("e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e06522490155"
                                         "5fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b");
        CHECK(ed25519_verify(sig.data(), nullptr, 0, pub.data()));
        const uint8_t one = 0x72;
        CHECK(!ed25519_verify(sig.data(), &one, 1, pub.data()));
        std::vector<uint8_t> sig2 = unhex("1b79abc415a34efe5915b4c1b53d2435e731b3c92d0ba440de29cab2999fa885"
                                          "bd0eb3c71dfd8df6fbecf8c0ef403e8902dec8e2abd00ab9b04b1df027929609");
        CHECK(ed25519_verify(sig2.data(), &one, 1, pub.data()));
        sig2[40] ^= 1;
        CHECK(!ed25519_verify(sig2.data(), &one, 1, pub.data()));
        std::vector<uint8_t> other = pub;
        other[0] ^= 1;
        CHECK(!ed25519_verify(sig.data(), nullptr, 0, other.data()));
    }

    /* base64url */
    {
        std::vector<uint8_t> b;
        CHECK(base64url_decode("", &b) && b.empty());
        CHECK(base64url_decode("Zg", &b) && b.size() == 1 && b[0] == 'f');
        CHECK(base64url_decode("Zg==", &b) && b.size() == 1);
        CHECK(base64url_decode("Zm9vYmE", &b) && std::string(b.begin(), b.end()) == "fooba");
        CHECK(base64url_decode("-_-_", &b) && b.size() == 3 && b[0] == 0xfb && b[1] == 0xff && b[2] == 0xbf);
        CHECK(!base64url_decode("Zm9v+", &b));
        CHECK(!base64url_decode("Z", &b));
    }

    const std::string valid = R"({"payload":"eyJ2IjoxLCJ0aWVyIjoicHJvIiwiZmVhdHVyZXMiOlsicHJvamVjdC51cHNjYWxpbmciLCJwcm9qZWN0LmZyYW1lLWdlbmVyYXRpb24iLCJyZWFkLmNhdGFsb2dzIl0sImRldmljZSI6IjYyZTEwYzUxYjZiOTkyYTVjMzQyNjJiNDNhMmRkNzdkIiwiaXNzdWVkIjoxODAwMDAwMDAwLCJleHBpcmVzIjoxODAyNTkyMDAwfQ","signature":"oYs8s9yCPriTRsA9auCg9OE5c5J6-P4FRnY3OoJRr51Yk10tWCl8B4DRn3RzAt8sbBIdy6PUjVr_UVeK7OQGAg"})";
    const std::string other_device = R"({"payload":"eyJ2IjoxLCJ0aWVyIjoicHJvIiwiZmVhdHVyZXMiOlsicHJvamVjdC51cHNjYWxpbmciLCJwcm9qZWN0LmZyYW1lLWdlbmVyYXRpb24iLCJyZWFkLmNhdGFsb2dzIl0sImRldmljZSI6IjAwMTEyMjMzNDQ1NTY2Nzc4ODk5YWFiYmNjZGRlZWZmIiwiaXNzdWVkIjoxODAwMDAwMDAwLCJleHBpcmVzIjoxODAyNTkyMDAwfQ","signature":"sPdFwJyEoJ0SX_Wh9QtG12YFLJ4HlRHZG6TQpQohlUiHtjS70Hv2OttvC40PmNbqCKlsjOwTkTYXJQTsAw2cCA"})";
    const std::string one_feature = R"({"payload":"eyJ2IjoxLCJ0aWVyIjoicHJvIiwiZmVhdHVyZXMiOlsicmVhZC5jYXRhbG9ncyJdLCJkZXZpY2UiOiI2MmUxMGM1MWI2Yjk5MmE1YzM0MjYyYjQzYTJkZDc3ZCIsImlzc3VlZCI6MTgwMDAwMDAwMCwiZXhwaXJlcyI6MTgwMjU5MjAwMH0","signature":"4m6Y_nbZLWqVvewezfx5FcdbA8PkdmclVopLQGl_vXXSFAJx9HHjIMrLlQWcuQicHq4g_ers5Xt2S0kp01yDBg"})";
    const std::string version2 = R"({"payload":"eyJ2IjoyLCJ0aWVyIjoicHJvIiwiZmVhdHVyZXMiOlsicHJvamVjdC51cHNjYWxpbmciLCJwcm9qZWN0LmZyYW1lLWdlbmVyYXRpb24iLCJyZWFkLmNhdGFsb2dzIl0sImRldmljZSI6IjYyZTEwYzUxYjZiOTkyYTVjMzQyNjJiNDNhMmRkNzdkIiwiaXNzdWVkIjoxODAwMDAwMDAwLCJleHBpcmVzIjoxODAyNTkyMDAwfQ","signature":"5Xl3bcHdcEF0tPN4G54o2jSdWIPFL03xZpyLE3w2RpngDG1rnG4A1Uzr3_Z0KQkL7zsiWi6aV2ZaSFQCGuS2DA"})";
    /* The payload with its keys in another order, spaces, and things this app does not know. */
    const std::string spaced = R"(
      { "signature" : "Q8Z_RupQYNpvco4p7BtuWOn_HTGQA76BecYdVUgpYXxCc58Eg4l2qmLYA350TG7VME9oTUHZqp--Mp-z5_qGBA",
        "later" : { "x" : [ 1, true, null, "y" ] },
        "payload" : "ewogICJleHBpcmVzIjogMTgwMjU5MjAwMCwgImlzc3VlZCI6IDE4MDAwMDAwMDAsCiAgImV4dHJhIjogeyJhIjogWzEsIDIsIHsiYiI6IG51bGx9XSwgImMiOiAieFwieSJ9LAogICJkZXZpY2UiOiAiNjJlMTBjNTFiNmI5OTJhNWMzNDI2MmI0M2EyZGQ3N2QiLCAiZmVhdHVyZXMiOiBbICJwcm9qZWN0LnVwc2NhbGluZyIgXSwgInRpZXIiOiAicHJvIiwgInYiOiAxIH0" }
    )";

    typedef Entitlement::Why Why;
    Entitlement e = check_entitlement(valid, device, issued + 100, pub.data());
    CHECK(e.valid() && e.why == Why::Ok);
    CHECK(e.issued == issued && e.expires == expires && e.features.size() == 3);
    CHECK(e.has("project.upscaling") && e.has("project.frame-generation") && e.has("read.catalogs"));
    CHECK(!e.has("project.other") && !e.has(""));

    /* Its last second, and the one after. */
    CHECK(check_entitlement(valid, device, expires - 1, pub.data()).valid());
    e = check_entitlement(valid, device, expires, pub.data());
    CHECK(!e.valid() && e.why == Why::Expired && !e.has("project.upscaling"));
    /* A clock a little behind is fine; a clock far behind is not believed. */
    CHECK(check_entitlement(valid, device, issued - 3600, pub.data()).valid());
    CHECK(check_entitlement(valid, device, issued - kEntitlementClockSlack - 1, pub.data()).why == Why::NotYet);

    /* Another computer's, by its own id and by ours. */
    CHECK(check_entitlement(other_device, device, issued + 100, pub.data()).why == Why::OtherDevice);
    CHECK(check_entitlement(valid, "00112233445566778899aabbccddeeff", issued + 100, pub.data()).why == Why::OtherDevice);
    CHECK(!check_entitlement(other_device, device, issued + 100, pub.data()).has("project.upscaling"));

    e = check_entitlement(one_feature, device, issued + 100, pub.data());
    CHECK(e.valid() && e.has("read.catalogs") && !e.has("project.upscaling") && !e.has("project.frame-generation"));
    CHECK(check_entitlement(version2, device, issued + 100, pub.data()).why == Why::Malformed);
    e = check_entitlement(spaced, device, issued + 100, pub.data());
    CHECK(e.valid() && e.has("project.upscaling") && e.features.size() == 1 && e.expires == expires);

    /* Another key signed nothing here. */
    {
        std::vector<uint8_t> other = pub;
        other[5] ^= 0x40;
        CHECK(check_entitlement(valid, device, issued + 100, other.data()).why == Why::BadSignature);
    }
    /* No file, an empty one, rubbish. */
    CHECK(check_entitlement("", device, issued, pub.data()).why == Why::Missing);
    CHECK(check_entitlement("  \r\n", device, issued, pub.data()).why == Why::Missing);
    const char* rubbish[] = { "{", "{}", "[]", "null", "{\"payload\":1}", "{\"payload\":\"e30\"}",
                              "{\"payload\":\"e30\",\"signature\":\"AAAA\"}", "{\"payload\":\"e30\",\"signature\":\"\"}",
                              "{\"payload\":\"!!\",\"signature\":\"AA\"}", "{\"payload\":\"e30\",\"signature\":\"AA\"",
                              "{\"payload\":\"e30\" \"signature\":\"AA\"}", "\"payload\"", "{\"a\":{\"a\":{\"a\":{\"a\":{\"a\":"
                              "{\"a\":{\"a\":{\"a\":{\"a\":{\"a\":{\"a\":{}}}}}}}}}}}}" };
    for (const char* r : rubbish)
        CHECK(check_entitlement(r, device, issued, pub.data()).why == Why::Malformed);

    /* Any one changed character of the payload or the signature makes it worthless;
       any prefix of the file is refused without reading past its end. */
    for (size_t i = 0; i < valid.size(); i++) {
        std::string t = valid;
        char c = t[i];
        if (c == '"' || c == '{' || c == '}' || c == ':' || c == ',')
            continue;
        t[i] = (c == 'A') ? 'B' : 'A';
        if (t == valid)
            continue;
        Entitlement x = check_entitlement(t, device, issued + 100, pub.data());
        /* (the letters of "payload" and "signature" themselves make it malformed) */
        CHECK(!x.valid());
    }
    for (size_t n = 0; n < valid.size(); n++)
        CHECK(!check_entitlement(valid.substr(0, n), device, issued + 100, pub.data()).valid());
    /* The payload of one with the signature of another. */
    {
        size_t at = valid.find("\"signature\"");
        size_t at2 = one_feature.find("\"signature\"");
        std::string mixed = valid.substr(0, at) + one_feature.substr(at2);
        CHECK(check_entitlement(mixed, device, issued + 100, pub.data()).why == Why::BadSignature);
    }
    /* Random bytes never count and never crash. */
    for (int round = 0; round < 300; round++) {
        std::string t = valid;
        int changes = 1 + (int)(rnd() % 4);
        for (int k = 0; k < changes; k++)
            t[rnd() % t.size()] = (char)(rnd() & 0xFF);
        if (t != valid)
            CHECK(!check_entitlement(t, device, issued + 100, pub.data()).valid());
    }
}

/* ---- frame generation: which picture when ---------------------------------------- */

struct PaceRun {
    int repeats;        /* refreshes of the screen with nothing new to show     */
    int backwards;      /* pictures that went back in time                      */
    uint64_t made, skipped;
};

/*
 * A game that makes a picture every `every` refreshes of the PSP's screen,
 * seen on a screen that refreshes every `tick_us`. Each frame arrives up to
 * `jitter_us` early or late.
 */
static PaceRun pace_run(int frames, int every, double tick_us, double phase_us, int jitter_us)
{
    FramePacer p;
    PaceRun r = {};
    const uint32_t psp_start = 0xFFF00000u;      /* the PSP's clock wraps on the way */
    auto arrival = [&](int j) {
        double jitter = jitter_us > 0 ? (double)(rnd() % (2 * (uint32_t)jitter_us + 1)) - jitter_us : 0.0;
        return (double)j * every * (double)kPspVblankUs + phase_us + jitter;
    };
    double next_tick = 0, last_pos = -1e9;
    int j = 0, newest = -1;
    double arrive = arrival(0);

    while (j < frames) {
        if (arrive <= next_tick) {
            p.on_frame(psp_start + (uint32_t)((uint64_t)j * every * kPspVblankUs), true);
            newest = j++;
            arrive = arrival(j);
            continue;
        }
        if (p.tick()) {
            /* Where in the game's time the picture is: frames count 1 apart. */
            double pos = newest - 1 + p.t();
            if (pos <= last_pos + 1e-6)
                r.backwards++;
            last_pos = pos;
        } else if (newest >= 2) {
            r.repeats++;
        }
        next_tick += tick_us;
    }
    r.made = p.made();
    r.skipped = p.skipped();
    return r;
}

static void test_pacing()
{
    const uint32_t V = (uint32_t)kPspVblankUs;

    /* The order of pictures, step by step. */
    {
        FramePacer p;
        CHECK(!p.tick() && p.t() == 1.0f);
        p.on_frame(1000, true);                         /* the first frame: itself */
        CHECK(p.steps() == 1 && p.waiting());
        CHECK(p.tick() && p.t() == 1.0f && !p.tick());
        p.on_frame(1000 + 2 * V, true);                 /* 30 fps: one picture in between */
        CHECK(p.steps() == 2 && p.t() == 0.0f);         /* until the screen asks: the frame before */
        CHECK(p.tick() && p.t() == 0.5f);
        CHECK(p.tick() && p.t() == 1.0f);
        CHECK(!p.tick() && p.t() == 1.0f && p.made() == 1);
        p.on_frame(1000 + 4 * V, false);                /* a cut: nothing in between */
        CHECK(p.steps() == 1 && p.tick() && p.t() == 1.0f && !p.tick());
        p.on_frame(1000 + 7 * V, true);                 /* 20 fps: two in between */
        CHECK(p.steps() == 3);
        CHECK(p.tick() && std::fabs(p.t() - 1.0f / 3) < 1e-6);
        CHECK(p.tick() && std::fabs(p.t() - 2.0f / 3) < 1e-6);
        /* The next frame comes before this one was shown itself: it is shown
           first, as the frame before the new one. */
        p.on_frame(1000 + 9 * V, true);
        CHECK(p.skipped() == 0);
        CHECK(p.tick() && p.t() == 0.0f);
        CHECK(p.tick() && p.t() == 0.5f);
        /* And one that overtakes a picture in between: that one is left out. */
        p.on_frame(1000 + 11 * V, true);
        CHECK(p.tick() && p.t() == 0.0f && p.tick() && p.t() == 0.5f && p.tick() && p.t() == 1.0f);
        p.on_frame(1000 + 13 * V, true);
        p.on_frame(1000 + 15 * V, true);
        CHECK(p.skipped() == 1);
        CHECK(p.tick() && p.t() == 0.0f && p.tick() && p.t() == 0.5f && p.tick() && p.t() == 1.0f && !p.tick());
        /* 60 fps, 15 fps, and a pause in the game. */
        p.on_frame(1000 + 16 * V, true);
        CHECK(p.steps() == 1);
        p.on_frame(1000 + 20 * V, true);
        CHECK(p.steps() == 4);
        p.on_frame(1000 + 25 * V, true);
        CHECK(p.steps() == 1);
        p.on_frame(1000 + 25 * V + 2 * V + 3000, true); /* the PSP's clock is not exact */
        CHECK(p.steps() == 2);
        p.reset();
        CHECK(!p.tick() && p.made() == 0 && p.skipped() == 0);
        p.on_frame(5, true);
        CHECK(p.steps() == 1 && p.t() == 1.0f);
    }
    /* A 30 fps game on a screen exactly as fast as the PSP's, with frames
       that arrive right at the refresh, a few milliseconds early or late:
       the worst case for showing each picture once. One refresh may be
       missed while it settles; after that every refresh has its picture. */
    {
        PaceRun r = pace_run(2000, 2, (double)kPspVblankUs, 0, 4000);
        CHECK(r.repeats <= 1 && r.skipped == 0 && r.backwards == 0);
        CHECK(r.made >= 1990 && r.made <= 2000);
        r = pace_run(2000, 2, (double)kPspVblankUs, 8000, 4000);
        CHECK(r.repeats == 0 && r.skipped == 0 && r.backwards == 0);
        r = pace_run(2000, 3, (double)kPspVblankUs, 0, 5000);      /* 20 fps */
        CHECK(r.repeats <= 1 && r.skipped == 0 && r.backwards == 0);
        CHECK(r.made >= 3980 && r.made <= 4000);
        r = pace_run(2000, 1, (double)kPspVblankUs, 0, 3000);      /* 60 fps: nothing made, nothing lost */
        CHECK(r.repeats <= 1 && r.skipped == 0 && r.backwards == 0 && r.made == 0);
    }
    /* A 60.00 Hz screen is a little faster than the PSP (59.94): in 67
       seconds it refreshes 4 times more than there are pictures. Those four
       repeats are all there is. */
    {
        PaceRun r = pace_run(2000, 2, 1000000.0 / 60.0, 0, 4000);
        CHECK(r.repeats >= 3 && r.repeats <= 6 && r.skipped == 0 && r.backwards == 0);
    }
    /* A slower screen (59.8 Hz) cannot show every picture: 9 or 10 are left
       out in 67 seconds, none shown twice. */
    {
        PaceRun r = pace_run(2000, 2, 1000000.0 / 59.8, 0, 4000);
        CHECK(r.repeats <= 1 && r.skipped >= 7 && r.skipped <= 12 && r.backwards == 0);
    }

    /* Telling a cut from motion. */
    {
        const int W = 480, H = 272;
        auto tiles = [&](std::vector<uint32_t>* out, int ox, int oy, int dim) {
            out->resize((size_t)W * H);
            for (int y = 0; y < H; y++) {
                for (int x = 0; x < W; x++) {
                    int wx = x + ox, wy = y + oy, tx = wx >> 4, ty = wy >> 4;
                    uint32_t h = (uint32_t)(tx * 7919 + ty * 104729) * 2654435761u;
                    uint32_t r = 40 + ((h >> 8) & 127), g = 40 + ((h >> 16) & 127), b = 40 + ((h >> 24) & 127);
                    if ((wx & 15) == 0 || (wy & 15) == 0)
                        r = g = b = 16;                         /* the tiles' edges */
                    r = r * (uint32_t)dim / 16, g = g * (uint32_t)dim / 16, b = b * (uint32_t)dim / 16;
                    (*out)[(size_t)y * W + x] = 0xFF000000u | r << 16 | g << 8 | b;
                }
            }
        };
        std::vector<uint32_t> a, b, c;
        tiles(&a, 0, 0, 16);
        FrameLook la = frame_look(a.data(), W, H);
        CHECK(la.pixels == (uint32_t)(W * H));
        CHECK(frames_apart(la, la) == 0 && frames_follow(la, la));
        /* Scrolled by half a tile, by a tile and a bit, and slanted. */
        tiles(&b, 8, 0, 16);
        CHECK(frames_apart(la, frame_look(b.data(), W, H)) < 30);
        tiles(&b, 21, 9, 16);
        CHECK(frames_follow(la, frame_look(b.data(), W, H)));
        /* A fade: a step of it follows, the whole of it does not. */
        tiles(&b, 0, 0, 15);
        CHECK(frames_follow(la, frame_look(b.data(), W, H)));
        tiles(&b, 0, 0, 4);
        CHECK(!frames_follow(la, frame_look(b.data(), W, H)));
        /* Another picture altogether. */
        c.assign((size_t)W * H, 0xFF102060u);
        CHECK(!frames_follow(la, frame_look(c.data(), W, H)));
        /* Another size, and nothing. */
        CHECK(!frames_follow(la, frame_look(a.data(), W, H / 2)));
        FrameLook none = frame_look(a.data(), 0, 0);
        CHECK(none.pixels == 0 && !frames_follow(none, none));
    }
}

int main()
{
    test_pacing();
    test_entitlement();

    if (g_fail) {
        std::printf("%d check(s) FAILED\n", g_fail);
        return 1;
    }
    std::printf("all Pro core tests passed\n");
    return 0;
}
