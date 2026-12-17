// Part of PSP-Projector Pro. Copyright (C) 2026 Mahir Hassan. All rights reserved.
// Not covered by the licence of the files outside this folder.

//! Raven Suite Pro in the Linux and macOS program: whether this computer's entitlement unlocks
//! the Upscaled and Pixel art pictures and frame generation, and frame generation's timing.
//!
//! Raven Suite (the hub) keeps the entitlement, a note signed by Raven Suite's licence service,
//! in `Raven Suite/entitlement.json` in the settings folder (paths.rs). This module reads that
//! file and names the computer as the hub does; the check itself and the timing are the core's
//! (pro/pc/src/core), the ones the Windows app uses, through native/ppj_pro_c.h.
//! PSP-Projector never goes online for the entitlement and never writes the file.
//!
//! The Pro version is built with this file in the place of desktop/src/pro.rs.

use std::ffi::{c_char, c_int, c_void, CStr};
use std::sync::OnceLock;

/// Frame generation shows each picture a little later; the sound is held back as much.
pub const FRAME_GEN_SOUND_MS: i32 = 25;

/// What the About message says more.
pub const ABOUT: &str = "\n\nThe “Upscaled” picture uses AMD FidelityFX Super Resolution 1 (© 2021 Advanced Micro Devices, Inc., MIT licence).";

/// What is said when a Pro feature is asked for that this computer has not unlocked.
pub fn locked(what: &str, pro: &Pro) -> String {
    let mut text = format!("{what} is part of Raven Suite Pro, the thank-you for people who support the project.\n\n");
    text += if pro.expired {
        "Raven Suite has not been able to check this computer's licence key for 30 days, so Pro is paused. Open Raven Suite once while the computer is online, then choose this again."
    } else if pro.found {
        "Raven Suite's Pro on this computer could not be confirmed. Open Raven Suite, look at its Pro page, then choose this again."
    } else {
        "Supporters switch it on in Raven Suite, the app that installs PSP-Projector: open its Pro page and enter the key. PSP-Projector then finds it by itself.\n\nMore at raven-suite.com"
    };
    text
}

// ---- the core's part ----------------------------------------------------------------------------

#[repr(C)]
struct CPacer(u8);

extern "C" {
    fn ppj_c_pacer_new() -> *mut CPacer;
    fn ppj_c_pacer_free(p: *mut CPacer);
    fn ppj_c_pacer_reset(p: *mut CPacer);
    fn ppj_c_pacer_on_frame(p: *mut CPacer, psp_us: u32, between: c_int);
    fn ppj_c_pacer_tick(p: *mut CPacer) -> c_int;
    fn ppj_c_pacer_t(p: *const CPacer) -> f32;
    fn ppj_c_pacer_steps(p: *const CPacer) -> c_int;
    fn ppj_c_pacer_made(p: *const CPacer) -> u64;
    fn ppj_c_pacer_skipped(p: *const CPacer) -> u64;
    #[cfg(test)]
    fn ppj_c_psp_vblank_us() -> i64;

    fn ppj_c_look_size() -> usize;
    fn ppj_c_frame_look(bgra: *const u32, width: c_int, height: c_int, look: *mut c_void);
    fn ppj_c_frames_follow(a: *const c_void, b: *const c_void) -> c_int;
    fn ppj_c_frames_apart(a: *const c_void, b: *const c_void) -> c_int;

    fn ppj_c_entitlement_check(text: *const c_char, len: usize, machine_id: *const c_char, now: i64, public_key: *const u8, features: *const *const c_char, count: c_int, has: *mut u8) -> c_int;
    fn ppj_c_entitlement_expired() -> c_int;
    #[cfg(test)]
    fn ppj_c_device_id(machine_id: *const c_char, out: *mut c_char);
}

/// One refresh of the PSP's screen, in microseconds (59.94 a second).
#[cfg(test)]
pub fn psp_vblank_us() -> i64 {
    // SAFETY: returns a constant.
    unsafe { ppj_c_psp_vblank_us() }
}

// ---- frame generation's timing ----------------------------------------------------------------

/// Which picture is shown when, with frame generation on (core/pacing.h).
pub struct Pacer(*mut CPacer);

impl Pacer {
    pub fn new() -> Pacer {
        // SAFETY: makes a new object, freed in Drop.
        Pacer(unsafe { ppj_c_pacer_new() })
    }
    pub fn reset(&mut self) {
        // SAFETY: `self.0` is the object made in `new`.
        unsafe { ppj_c_pacer_reset(self.0) }
    }
    /// A frame arrived that the PSP copied at `psp_us`; `between` says pictures can be made
    /// between the frame before and this one.
    pub fn on_frame(&mut self, psp_us: u32, between: bool) {
        // SAFETY: as in `reset`.
        unsafe { ppj_c_pacer_on_frame(self.0, psp_us, between as c_int) }
    }
    /// The screen takes its next picture. True if there is another one to show.
    pub fn tick(&mut self) -> bool {
        // SAFETY: as in `reset`.
        unsafe { ppj_c_pacer_tick(self.0) != 0 }
    }
    /// What is to be on the screen: 1 the newest frame, 0 the one before, else in between.
    pub fn t(&self) -> f32 {
        // SAFETY: as in `reset`.
        unsafe { ppj_c_pacer_t(self.0) }
    }
    pub fn steps(&self) -> i32 {
        // SAFETY: as in `reset`.
        unsafe { ppj_c_pacer_steps(self.0) }
    }
    pub fn made(&self) -> u64 {
        // SAFETY: as in `reset`.
        unsafe { ppj_c_pacer_made(self.0) }
    }
    pub fn skipped(&self) -> u64 {
        // SAFETY: as in `reset`.
        unsafe { ppj_c_pacer_skipped(self.0) }
    }
}

impl Drop for Pacer {
    fn drop(&mut self) {
        // SAFETY: made in `new`, freed once.
        unsafe { ppj_c_pacer_free(self.0) }
    }
}

/// What a frame looks like, in a few numbers: enough to tell a cut from motion.
#[derive(Clone)]
pub struct Look(Vec<u64>);

impl Look {
    pub fn of(bgra: &[u32], width: usize, height: usize) -> Look {
        assert!(bgra.len() >= width * height);
        // SAFETY: the buffer holds ppj_c_look_size() bytes, aligned for anything in it; the
        // pixels are width x height words.
        unsafe {
            let mut look = vec![0u64; ppj_c_look_size().div_ceil(8)];
            ppj_c_frame_look(bgra.as_ptr(), width as c_int, height as c_int, look.as_mut_ptr().cast());
            Look(look)
        }
    }
    /// True if `next` may be the same scene a moment later: pictures between the two make
    /// sense. False for a cut.
    pub fn followed_by(&self, next: &Look) -> bool {
        // SAFETY: both were filled by ppj_c_frame_look.
        unsafe { ppj_c_frames_follow(self.0.as_ptr().cast(), next.0.as_ptr().cast()) != 0 }
    }
    /// How unlike the two frames' colours are (core/pacing.h).
    pub fn apart(&self, other: &Look) -> i32 {
        // SAFETY: as above.
        unsafe { ppj_c_frames_apart(self.0.as_ptr().cast(), other.0.as_ptr().cast()) }
    }
}

// ---- Raven Suite Pro --------------------------------------------------------------------------

/// What the entitlement's check said, and which of the asked features it unlocks.
pub struct Checked {
    pub good: bool,
    pub expired: bool,
    /// Entitlement::Why as a number, for the log.
    pub why: i32,
    pub has: Vec<bool>,
}

/// Checks the text of entitlement.json for the computer with this machine ID, at the time
/// `now` (Unix seconds), against the licence service's public key.
pub fn entitlement_check(text: &str, machine_id: &str, now: i64, public_key: &[u8; 32], features: &[&CStr]) -> Checked {
    let Ok(machine_id) = std::ffi::CString::new(machine_id) else {
        return Checked { good: false, expired: false, why: -1, has: vec![false; features.len()] };
    };
    let names: Vec<*const c_char> = features.iter().map(|f| f.as_ptr()).collect();
    let mut has = vec![0u8; features.len()];
    // SAFETY: the text is given with its length, the other strings end in 0, and `has` has
    // room for one byte a feature.
    let why = unsafe { ppj_c_entitlement_check(text.as_ptr().cast(), text.len(), machine_id.as_ptr(), now, public_key.as_ptr(), names.as_ptr(), names.len() as c_int, has.as_mut_ptr()) };
    // SAFETY: returns a constant.
    let expired = why == unsafe { ppj_c_entitlement_expired() };
    Checked { good: why == 0, expired, why, has: has.iter().map(|&h| h != 0).collect() }
}

/// The device ID the licence service knows a computer by, for its machine ID (the check works
/// it out by itself; the tests look at it).
#[cfg(test)]
pub fn device_id(machine_id: &str) -> String {
    let Ok(machine_id) = std::ffi::CString::new(machine_id) else { return String::new() };
    let mut out = [0 as c_char; 33];
    // SAFETY: `out` has the 33 bytes the function writes, the last one 0.
    unsafe {
        ppj_c_device_id(machine_id.as_ptr(), out.as_mut_ptr());
        CStr::from_ptr(out.as_ptr()).to_string_lossy().into_owned()
    }
}

// ---- the entitlement ----------------------------------------------------------------------------


/// The licence service's public key (Ed25519). Only the service can sign.
const PUBLIC_KEY: [u8; 32] = [
    0x51, 0x98, 0x72, 0x08, 0xfe, 0x22, 0x04, 0xcf, 0x9e, 0x38, 0xab, 0x04, 0xa2, 0xed, 0xda, 0x24,
    0xd7, 0xe1, 0xdf, 0x63, 0xea, 0x1e, 0x1c, 0x25, 0x4e, 0x83, 0x72, 0x7a, 0x27, 0x28, 0xef, 0xfe,
];

const UPSCALING: &CStr = c"project.upscaling";
const FRAME_GENERATION: &CStr = c"project.frame-generation";

/// What Raven Suite Pro unlocks on this computer.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub struct Pro {
    /// The "Upscaled" and "Pixel art" pictures.
    pub upscaling: bool,
    pub frame_generation: bool,
    /// There is an entitlement, good or not (for the message).
    pub found: bool,
    /// It was good, but the hub has not renewed it for 30 days.
    pub expired: bool,
}

/// True in a build that has the Pro features without an entitlement (the `pro-unlocked`
/// feature, for trying them; never a released version).
pub fn unlocked_build() -> bool {
    cfg!(feature = "pro-unlocked")
}

/// Reads and checks the entitlement. Cheap enough to call when a menu opens.
pub fn check() -> Pro {
    if unlocked_build() {
        return Pro { upscaling: true, frame_generation: true, found: true, expired: false };
    }
    let text = crate::paths::entitlement_file().and_then(|path| read_small(&path));
    let now = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(0, |d| d.as_secs() as i64);
    check_text(text.as_deref(), machine_id(), now, &PUBLIC_KEY)
}

/// The check on the file's text, for the computer with this machine ID.
pub fn check_text(text: Option<&str>, machine_id: Option<&str>, now: i64, key: &[u8; 32]) -> Pro {
    let (Some(text), Some(machine_id)) = (text, machine_id) else { return Pro::default() };
    let checked = entitlement_check(text, machine_id.trim(), now, key, &[UPSCALING, FRAME_GENERATION]);
    let pro = Pro { upscaling: checked.has[0], frame_generation: checked.has[1], found: true, expired: checked.expired };
    crate::log!(
        "pro: entitlement {} ({}); upscaling {}, frame generation {}",
        if checked.good { "good" } else { "not good" },
        checked.why,
        pro.upscaling as i32,
        pro.frame_generation as i32
    );
    pro
}

/// The whole file, if it is there and small.
fn read_small(path: &std::path::Path) -> Option<String> {
    let bytes = std::fs::read(path).ok()?;
    (bytes.len() < 16384).then(|| String::from_utf8_lossy(&bytes).into_owned())
}

/// What the system calls this installation; the hub names the computer by it.
fn machine_id() -> Option<&'static str> {
    static ID: OnceLock<Option<String>> = OnceLock::new();
    ID.get_or_init(read_machine_id).as_deref()
}

/// Linux: `/etc/machine-id`, or `/var/lib/dbus/machine-id` when the first is missing or empty.
#[cfg(all(unix, not(target_os = "macos")))]
fn read_machine_id() -> Option<String> {
    let read = |path: &str| std::fs::read_to_string(path).ok();
    linux_machine_id(read("/etc/machine-id"), read("/var/lib/dbus/machine-id"))
}

#[cfg_attr(not(all(unix, not(target_os = "macos"))), allow(dead_code))]
fn linux_machine_id(etc: Option<String>, dbus: Option<String>) -> Option<String> {
    [etc, dbus].into_iter().flatten().map(|text| text.trim().to_string()).find(|id| !id.is_empty())
}

/// macOS: the platform UUID, as `ioreg -rd1 -c IOPlatformExpertDevice` prints it.
#[cfg(target_os = "macos")]
fn read_machine_id() -> Option<String> {
    let output = std::process::Command::new("/usr/sbin/ioreg").args(["-rd1", "-c", "IOPlatformExpertDevice"]).output().ok()?;
    platform_uuid_from_ioreg(&String::from_utf8_lossy(&output.stdout))
}

/// The line `"IOPlatformUUID" = "A5F4C9B2-…"` of ioreg's output.
#[cfg_attr(not(target_os = "macos"), allow(dead_code))]
fn platform_uuid_from_ioreg(output: &str) -> Option<String> {
    output.lines().find_map(|line| {
        let rest = line.trim().strip_prefix("\"IOPlatformUUID\"")?.trim_start().strip_prefix('=')?;
        let value = rest.trim().strip_prefix('"')?.strip_suffix('"')?.trim();
        (!value.is_empty()).then(|| value.to_string())
    })
}

#[cfg(windows)]
fn read_machine_id() -> Option<String> {
    crate::win::machine_guid()
}

#[cfg(test)]
mod tests {
    use super::*;

    /// The sample of raven-suite's docs/entitlement.md: signed with the documented test key,
    /// for the documented machine GUID, issued 2026-12-09 12:00 UTC, good for 30 days. It
    /// unlocks project.upscaling, project.frame-generation and read.catalogs.
    const SAMPLE: &str = r#"{
  "payload": "eyJ2IjoxLCJ0aWVyIjoicHJvIiwiZmVhdHVyZXMiOlsicHJvamVjdC51cHNjYWxpbmciLCJwcm9qZWN0LmZyYW1lLWdlbmVyYXRpb24iLCJyZWFkLmNhdGFsb2dzIl0sImRldmljZSI6IjkyZDI2NTg2YzlmOGY5YzUzNDFmODFiZWUzMjkxNGY2IiwiaXNzdWVkIjoxNzk2ODE3NjAwLCJleHBpcmVzIjoxNzk5NDA5NjAwfQ",
  "signature": "v07jNZWeYTkVU9DpPloDjtBM2P5mkFcZktmyq82-HfwDt22A_tbSYUL5e_lwQOWCMn4FrtUPMIbDwkUd3gO-AA"
}"#;
    const SAMPLE_KEY_HEX: &str = "ea4a6c63e29c520abef5507b132ec5f9954776aebebe7b92421eea691446d22c";
    const SAMPLE_MACHINE: &str = "6F9619FF-8B86-D011-B42D-00C04FC964FF";
    const NOW: i64 = 1_796_817_600;

    fn sample_key() -> [u8; 32] {
        let mut k = [0u8; 32];
        for (i, b) in k.iter_mut().enumerate() {
            *b = u8::from_str_radix(&SAMPLE_KEY_HEX[i * 2..i * 2 + 2], 16).unwrap();
        }
        k
    }

    #[test]
    fn the_documented_sample_unlocks_both_features_with_the_test_key_only() {
        let pro = check_text(Some(SAMPLE), Some(SAMPLE_MACHINE), NOW, &sample_key());
        assert_eq!(pro, Pro { upscaling: true, frame_generation: true, found: true, expired: false });
        // The machine ID as a file gives it: in any capitals, with a line break.
        let pro = check_text(Some(SAMPLE), Some("6f9619ff-8b86-d011-b42d-00c04fc964ff\n"), NOW, &sample_key());
        assert!(pro.upscaling && pro.frame_generation);
        // Not with the real key, not on another computer, not after 30 days.
        let locked = Pro { found: true, ..Pro::default() };
        assert_eq!(check_text(Some(SAMPLE), Some(SAMPLE_MACHINE), NOW, &PUBLIC_KEY), locked);
        assert_eq!(check_text(Some(SAMPLE), Some("b08dfa6083e7567a1921a715000001fb"), NOW, &sample_key()), locked);
        let late = check_text(Some(SAMPLE), Some(SAMPLE_MACHINE), 1_799_409_600, &sample_key());
        assert_eq!(late, Pro { expired: true, ..locked });
        assert_eq!(check_text(Some("{}"), Some(SAMPLE_MACHINE), NOW, &sample_key()), locked);
    }

    #[test]
    fn without_a_file_or_a_machine_id_there_is_no_pro() {
        assert_eq!(check_text(None, Some(SAMPLE_MACHINE), NOW, &sample_key()), Pro::default());
        assert_eq!(check_text(Some(SAMPLE), None, NOW, &sample_key()), Pro::default());
    }

    #[test]
    fn the_built_in_key_is_the_licence_services() {
        let hex: String = PUBLIC_KEY.iter().map(|b| format!("{b:02x}")).collect();
        assert_eq!(hex, "51987208fe2204cf9e38ab04a2edda24d7e1df63ea1e1c254e83727a2728effe");
    }

    #[test]
    fn the_machine_id_is_read_as_the_hub_reads_it() {
        let id = |etc: Option<&str>, dbus: Option<&str>| linux_machine_id(etc.map(String::from), dbus.map(String::from));
        assert_eq!(id(Some("b08dfa6083e7567a1921a715000001fb\n"), Some("other")).as_deref(), Some("b08dfa6083e7567a1921a715000001fb"));
        assert_eq!(id(None, Some("dbus-id\n")).as_deref(), Some("dbus-id"));
        assert_eq!(id(Some("\n"), Some("dbus-id")).as_deref(), Some("dbus-id"));
        assert_eq!(id(Some(""), None), None);

        let output = r#"+-o J314sAP  <class IOPlatformExpertDevice, id 0x100000202, registered, matched, active, busy 0 (0 ms), retain 39>
    {
      "IOPlatformSerialNumber" = "XXXXXXXXXX"
      "IOPlatformUUID" = "A5F4C9B2-3D6E-4F70-8A12-B3C4D5E6F708"
      "model" = <"MacBookPro18,3">
    }
"#;
        assert_eq!(platform_uuid_from_ioreg(output).as_deref(), Some("A5F4C9B2-3D6E-4F70-8A12-B3C4D5E6F708"));
        assert_eq!(platform_uuid_from_ioreg("no such line"), None);
        assert_eq!(platform_uuid_from_ioreg(r#"  "IOPlatformUUID" = """#), None);
    }

    #[test]
    fn this_computer_has_a_machine_id() {
        // Not in a container without one; where there is one, it names a device.
        if let Some(id) = machine_id() {
            assert_eq!(device_id(id.trim()).len(), 32);
        }
    }

    #[test]
    fn a_cut_is_told_from_motion() {
        let grey = vec![0xFF80_8080u32; 480 * 272];
        let mut moved = grey.clone();
        moved[..480 * 20].fill(0xFF90_9090);
        let red = vec![0xFFFF_0000u32; 480 * 272];
        let (a, b, c) = (Look::of(&grey, 480, 272), Look::of(&moved, 480, 272), Look::of(&red, 480, 272));
        assert!(a.followed_by(&a) && a.followed_by(&b));
        assert!(!a.followed_by(&c));
        assert!(a.apart(&c) > a.apart(&b));
    }

    #[test]
    fn the_pacer_gives_a_30_fps_game_a_picture_in_between() {
        let mut pacer = Pacer::new();
        pacer.on_frame(0, false);
        assert!(pacer.tick());
        assert_eq!(pacer.t(), 1.0);
        pacer.on_frame(33_366, true);
        assert_eq!(pacer.steps(), 2);
        assert!(pacer.tick());
        assert_eq!(pacer.t(), 0.5);
        assert!(pacer.tick());
        assert_eq!(pacer.t(), 1.0);
        assert!(!pacer.tick());
        assert_eq!((pacer.made(), pacer.skipped()), (1, 0));
    }

    #[test]
    fn device_ids_are_the_hubs() {
        // The examples in raven-suite's docs/entitlement.md.
        assert_eq!(device_id("6F9619FF-8B86-D011-B42D-00C04FC964FF"), "92d26586c9f8f9c5341f81bee32914f6");
        assert_eq!(device_id("b08dfa6083e7567a1921a715000001fb"), "3792f1131b82015fdd3da045a919050b");
        assert_eq!(device_id("A5F4C9B2-3D6E-4F70-8A12-B3C4D5E6F708"), "988e10489a9c89c0e2c203959148dde3");
    }

    #[test]
    fn one_refresh_of_the_psps_screen() {
        assert_eq!(psp_vblank_us(), 16_683);
    }
}
