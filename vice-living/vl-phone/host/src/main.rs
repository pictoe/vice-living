//! Vice Living's phone host (ViceLivingPhone.exe), a fork of phone-kit 0.3.0's web host (dazacode/phone-kit,
//! MIT OR Apache-2.0). It is Vice Living's own: it only shows Vice Living's apps, from Vice Living's own folder, and it
//! never touches phone-kit or any other mod's files, so it runs beside phone-kit and its apps without either noticing.
//!
//! Started by ViceLivingLink.asi (a VISE plugin). Talks JSON lines: commands on stdin, messages on stdout, its own log
//! on stderr (the plugin sends that to ViceLivingPhone.log in Vice Living's folder).
//!
//! What changed from phone-kit's host:
//! - Every folder comes from the plugin as a full path (--runner, --data). phone-kit worked out the game folder by going
//!   up from its own scripts\phone_kit folder, which found nothing with the game right on a drive (E:\VODKA, issue #3).
//! - The pages are served from Vice Living's own phone folder (<data>\phone), so the photos are read where Vice Living
//!   keeps them and nothing is copied into the scripts folder but the frames and the seven icons VISE draws.
//! - The files the apps read and append to are a fixed list in Vice Living's folder (FILES below).
//! - Its own WebView2 profile (%LOCALAPPDATA%\ViceLiving\WebView2) and window class, so it can run beside phone-kit's.
//!
//! One hidden WebView2 renders the open app at 690 x 1206 (a 345 x 603 CSS viewport at 2x). While an app is open the page
//! is captured as a JPEG up to 30 times a second; a capture that differs from the last one is written to
//! `<runner>\scripts\vice_living\frames\` and announced with `{"t":"frame",...}`, so a still page costs the game nothing.
//!
//! `--render <app> --frames <n> [--pad up,down,a]` renders an app without the game (for tests) and exits.
#![windows_subsystem = "windows"]

mod capture;
mod own_size;

use std::cell::RefCell;
use std::collections::{hash_map::DefaultHasher, HashMap};
use std::hash::{Hash, Hasher};
use std::io::{BufRead, Write};
use std::path::{Path, PathBuf};
use std::sync::mpsc;
use std::time::{Duration, Instant};

use serde_json::{json, Value};
use webview2_com::Microsoft::Web::WebView2::Win32::*;
use webview2_com::{
    AddScriptToExecuteOnDocumentCreatedCompletedHandler, CoTaskMemPWSTR, CoreWebView2EnvironmentOptions,
    CreateCoreWebView2ControllerCompletedHandler, CreateCoreWebView2EnvironmentCompletedHandler,
    NavigationStartingEventHandler, NewWindowRequestedEventHandler, WebMessageReceivedEventHandler,
};
use windows::core::{w, Interface, PWSTR};
use windows::Win32::Foundation::*;
use windows::Win32::System::Com::*;
use windows::Win32::System::LibraryLoader::GetModuleHandleW;
use windows::Win32::System::Threading::*;
use windows::Win32::UI::HiDpi::*;
use windows::Win32::UI::WindowsAndMessaging::*;

/// The phone screen's render target size (Palmshift and vise-trailer use the same).
pub const W: i32 = 690;
pub const H: i32 = 1206;
const ZOOM: f64 = 2.0;
/// Frame files kept. Each has a name of its own: the game may still hold a picture made from an older one.
const FRAMES_KEPT: u64 = 32;
const CAPTURE_EVERY: Duration = Duration::from_millis(33);
const HOST_NAME: &str = "app.vice-living";
const VERSION: &str = env!("CARGO_PKG_VERSION");

/// The files the apps use, all in <data>\phone: (name the page asks for, file, append allowed).
const FILES: &[(&str, &str, bool)] = &[
    ("catalog", "catalog.json", false),
    ("results", "results.json", false),
    ("furniture", "furniture.json", false),
    ("clothes", "clothes.json", false),
    ("pets", "pets.json", false),
    ("modshop", "modshop.json", false),
    ("cards", "cards.json", false),
    ("requests", "requests.txt", true),
];

/// Prints one message line on stdout (the plugin turns it into a Luau event).
pub fn send(v: Value) {
    let mut out = std::io::stdout().lock();
    let _ = writeln!(out, "{v}");
    let _ = out.flush();
}

pub fn log(m: impl AsRef<str>) {
    let mut err = std::io::stderr().lock();
    let _ = writeln!(err, "{}", m.as_ref());
    let _ = err.flush();
}

struct Args {
    runner: PathBuf,
    data: PathBuf,
    pid: Option<u32>,
    render: Option<String>,
    frames: u32,
    debug: bool,
    pad: Vec<String>,
}

fn args() -> Result<Args, String> {
    let mut a = Args { runner: PathBuf::new(), data: PathBuf::new(), pid: None, render: None, frames: 1, debug: false, pad: Vec::new() };
    let mut it = std::env::args().skip(1);
    while let Some(k) = it.next() {
        match k.as_str() {
            "--runner" => a.runner = it.next().map(PathBuf::from).ok_or("--runner needs a folder")?,
            "--data" => a.data = it.next().map(PathBuf::from).ok_or("--data needs a folder")?,
            "--pid" => a.pid = it.next().and_then(|p| p.parse().ok()),
            "--render" => a.render = it.next(),
            "--frames" => a.frames = it.next().and_then(|n| n.parse().ok()).unwrap_or(1),
            "--debug" => a.debug = true,
            "--pad" => {
                a.pad = it.next().unwrap_or_default().split(',').map(|b| b.trim().to_string()).filter(|b| !b.is_empty()).collect()
            }
            other => return Err(format!("unknown argument {other}")),
        }
    }
    if !a.runner.is_dir() {
        return Err(format!("--runner {} is not a folder", a.runner.display()));
    }
    if !a.data.join("phone").join("app").join("index.html").is_file() {
        return Err(format!(
            "{} has no phone\\app\\index.html: Vice Living's phone pages are missing (copy the whole ViceLiving folder from the release)",
            a.data.display()
        ));
    }
    Ok(a)
}

/// Everything the window's timer works on. Lives on the UI thread only.
struct Host {
    hwnd: HWND,
    phone: PathBuf,  // <data>\phone, served as https://app.vice-living/
    frames: PathBuf, // <runner>\scripts\vice_living\frames
    icons: PathBuf,  // <runner>\scripts\vice_living\icons
    debug: bool,
    rx: mpsc::Receiver<String>,
    game: Option<HANDLE>,
    view: Option<View>,
    app: Option<String>,
    seq: u64,
    last_hash: u64,
    last_capture: Instant,
    capturing: bool,
    took: (u32, u32, Duration, Duration), // since the app opened: captures, new pictures among them, their time in all, the longest
    render: Option<(u32, u32)>, // (frames wanted, frames written) in --render mode
    pad: std::collections::VecDeque<String>, // --pad: buttons pressed one by one in --render mode
    next_pad: Instant,
    quit: bool,
}

struct View {
    controller: ICoreWebView2Controller,
    webview: ICoreWebView2,
}

thread_local! {
    static HOST: RefCell<Option<Host>> = const { RefCell::new(None) };
    /// Set while WebView2 starts: its waits pump messages, and the timer must not run then.
    static STARTING: std::cell::Cell<bool> = const { std::cell::Cell::new(false) };
}

fn with_host<R>(f: impl FnOnce(&mut Host) -> R) -> Option<R> {
    HOST.with(|h| h.borrow_mut().as_mut().map(f))
}

fn main() {
    let a = match args() {
        Ok(a) => a,
        Err(e) => {
            log(format!("ViceLivingPhone: {e}"));
            send(json!({"t": "fatal", "why": e}));
            std::process::exit(2);
        }
    };
    if let Err(e) = run(a) {
        log(format!("ViceLivingPhone: {e}"));
        send(json!({"t": "fatal", "why": e}));
        std::process::exit(3);
    }
}

fn fresh_dir(dir: &Path) -> Result<(), String> {
    std::fs::create_dir_all(dir).map_err(|e| format!("cannot create {}: {e}", dir.display()))?;
    for e in std::fs::read_dir(dir).into_iter().flatten().flatten() {
        let _ = std::fs::remove_file(e.path());
    }
    Ok(())
}

fn run(a: Args) -> Result<(), String> {
    unsafe {
        CoInitializeEx(None, COINIT_APARTMENTTHREADED).ok().map_err(|e| e.to_string())?;
        let _ = SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    }
    let phone = a.data.join("phone");
    let own = a.runner.join("scripts").join("vice_living");
    let frames = own.join("frames");
    let icons = own.join("icons");
    fresh_dir(&frames)?;
    std::fs::create_dir_all(&icons).map_err(|e| format!("cannot create {}: {e}", icons.display()))?;

    // stdin lines go to the UI thread through a channel; the timer drains it.
    let (tx, rx) = mpsc::channel::<String>();
    if a.render.is_none() {
        std::thread::spawn(move || {
            for line in std::io::stdin().lock().lines() {
                let Ok(line) = line else { break };
                if tx.send(line).is_err() {
                    break;
                }
            }
            let _ = tx.send(r#"{"t":"quit"}"#.into());
        });
    }

    let game = a.pid.and_then(|pid| unsafe { OpenProcess(PROCESS_SYNCHRONIZE, false, pid).ok() });
    let hwnd = create_window()?;
    let host = Host {
        hwnd,
        phone: phone.clone(),
        frames,
        icons,
        debug: a.debug,
        rx,
        game,
        view: None,
        app: None,
        seq: 0,
        last_hash: 0,
        last_capture: Instant::now(),
        capturing: false,
        took: Default::default(),
        render: a.render.as_ref().map(|_| (a.frames, 0)),
        pad: a.pad.into_iter().collect(),
        next_pad: Instant::now() + Duration::from_millis(1500),
        quit: false,
    };
    HOST.with(|h| *h.borrow_mut() = Some(host));

    log(format!("ViceLivingPhone {VERSION}: pages from {}", phone.display()));
    send_apps();
    if let Some(app) = a.render {
        open(&app);
    }

    unsafe {
        SetTimer(Some(hwnd), 1, 16, None);
        let mut msg = MSG::default();
        while GetMessageW(&mut msg, None, 0, 0).as_bool() {
            let _ = TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if with_host(|h| h.quit).unwrap_or(true) {
                break;
            }
        }
    }
    with_host(|h| {
        if let Some(v) = h.view.take() {
            unsafe {
                let _ = v.controller.Close();
            }
        }
    });
    Ok(())
}

/// The apps, from <data>\phone\app\apps.json: [{"id", "label", "icon"}]. Each icon is copied to
/// <runner>\scripts\vice_living\icons\<id>.png, where VISE can load it; the runtime gets its path inside scripts\.
fn send_apps() {
    let Some((phone, icons)) = with_host(|h| (h.phone.clone(), h.icons.clone())) else { return };
    let list_file = phone.join("app").join("apps.json");
    let apps: Vec<Value> = match std::fs::read_to_string(&list_file)
        .map_err(|e| e.to_string())
        .and_then(|t| serde_json::from_str::<Vec<Value>>(t.trim_start_matches('\u{feff}')).map_err(|e| e.to_string()))
    {
        Ok(v) => v,
        Err(e) => {
            log(format!("cannot read {}: {e}", list_file.display()));
            Vec::new()
        }
    };
    let words = language(&phone);
    let mut list = Vec::new();
    for a in apps {
        let (Some(id), Some(label)) = (a["id"].as_str(), a["label"].as_str()) else { continue };
        if id.is_empty() || !id.bytes().all(|b| b.is_ascii_lowercase() || b.is_ascii_digit() || b == b'-') {
            continue;
        }
        let mut icon = Value::Null;
        if let Some(src) = a["icon"].as_str().filter(|s| safe_file(s)) {
            let from = phone.join(src);
            let to = icons.join(format!("{id}.png"));
            let same = std::fs::metadata(&from).ok().zip(std::fs::metadata(&to).ok()).is_some_and(|(f, t)| f.len() == t.len());
            if same || std::fs::copy(&from, &to).is_ok() {
                icon = json!(format!("vice_living/icons/{id}.png"));
            } else {
                log(format!("app {id}: no icon at {}", from.display()));
            }
        }
        // The home screen is written in the game's own Western letters: a name in others (Chinese, Cyrillic) would be a row of boxes, so it stays English there.
        let label = words.get(label).map(|s| s.as_str()).filter(|s| s.chars().all(western)).unwrap_or(label);
        list.push(json!({"id": id, "label": label, "icon": icon}));
    }
    send(json!({"t": "apps", "list": list, "version": VERSION}));
}

/// The chosen language's texts (<data>\phone\lang.txt has its code, written by the mod): "English = translation" lines
/// of app\lang\<code>.txt. Empty for English.
fn language(phone: &Path) -> HashMap<String, String> {
    let code = std::fs::read_to_string(phone.join("lang.txt")).unwrap_or_default();
    let code = code.trim();
    if code.len() != 5 || !code.bytes().all(|b| b.is_ascii_alphabetic() || b == b'-') {
        return HashMap::new();
    }
    std::fs::read_to_string(phone.join("app").join("lang").join(format!("{code}.txt")))
        .unwrap_or_default()
        .lines()
        .filter(|l| !l.starts_with('#'))
        .filter_map(|l| l.split_once(" = "))
        .map(|(a, b)| (a.trim().to_string(), b.trim().to_string()))
        .collect()
}

fn western(c: char) -> bool {
    (c as u32) < 0x180 || "\u{152}\u{153}\u{2019}\u{2013}\u{2026}".contains(c)
}

fn safe_file(name: &str) -> bool {
    !name.is_empty() && !name.contains("..") && !name.starts_with(['/', '\\']) && !name.contains(':')
}

fn create_window() -> Result<HWND, String> {
    unsafe {
        let instance = GetModuleHandleW(None).map_err(|e| e.to_string())?;
        let class = WNDCLASSW {
            lpfnWndProc: Some(window_proc),
            hInstance: instance.into(),
            lpszClassName: w!("ViceLivingPhoneHost"),
            ..Default::default()
        };
        RegisterClassW(&class);
        // A real, shown window far off screen: WebView2 keeps rendering it (a hidden one is throttled).
        let hwnd = CreateWindowExW(
            WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
            w!("ViceLivingPhoneHost"),
            w!("Vice Living phone"),
            WS_POPUP,
            -20000,
            -20000,
            W,
            H,
            None,
            None,
            Some(instance.into()),
            None,
        )
        .map_err(|e| e.to_string())?;
        let _ = ShowWindow(hwnd, SW_SHOWNOACTIVATE);
        Ok(hwnd)
    }
}

extern "system" fn window_proc(hwnd: HWND, msg: u32, wp: WPARAM, lp: LPARAM) -> LRESULT {
    if msg == WM_TIMER {
        tick();
        return LRESULT(0);
    }
    unsafe { DefWindowProcW(hwnd, msg, wp, lp) }
}

/// Every 16 ms: commands, the game's health, and a capture when one is due.
fn tick() {
    if STARTING.with(|s| s.get()) {
        return;
    }
    let lines: Vec<String> = with_host(|h| h.rx.try_iter().collect()).unwrap_or_default();
    for line in lines {
        match serde_json::from_str::<Value>(&line) {
            Ok(v) => command(&v),
            Err(e) => log(format!("bad command ({e}): {line}")),
        }
    }
    let game_gone = with_host(|h| h.game.is_some_and(|g| unsafe { WaitForSingleObject(g, 0) } == WAIT_OBJECT_0)).unwrap_or(false);
    if game_gone {
        log("the game is gone; quitting");
        with_host(|h| h.quit = true);
        unsafe { PostQuitMessage(0) };
        return;
    }
    let press = with_host(|h| {
        if h.view.is_none() || h.pad.is_empty() || Instant::now() < h.next_pad {
            return None;
        }
        h.next_pad = Instant::now() + Duration::from_millis(400);
        h.pad.pop_front()
    })
    .flatten();
    if let Some(b) = press {
        log(format!("pad {b}"));
        post_to_page(&json!({"t": "pad", "b": b}));
    }
    let due = with_host(|h| h.view.is_some() && h.app.is_some() && !h.capturing && h.last_capture.elapsed() >= CAPTURE_EVERY)
        .unwrap_or(false);
    if due {
        start_capture();
    }
}

fn command(v: &Value) {
    match v["t"].as_str().unwrap_or("") {
        "hello" | "apps" => send_apps(),
        "open" => {
            if let Some(app) = v["app"].as_str() {
                open(app);
            }
        }
        "close" => close(),
        "quit" => {
            close();
            with_host(|h| h.quit = true);
            unsafe { PostQuitMessage(0) };
        }
        // Everything else is for the page: pad buttons, replies to calls, events.
        "pad" | "reply" | "event" => post_to_page(v),
        other => log(format!("unknown command {other}")),
    }
}

fn post_to_page(v: &Value) {
    with_host(|h| {
        if let Some(view) = &h.view {
            let text = v.to_string();
            let text = CoTaskMemPWSTR::from(text.as_str());
            unsafe {
                if let Err(e) = view.webview.PostWebMessageAsJson(*text.as_ref().as_pcwstr()) {
                    log(format!("could not post to the page: {e}"));
                }
            }
        }
    });
}

fn open(app: &str) {
    if app.is_empty() || !app.bytes().all(|b| b.is_ascii_lowercase() || b.is_ascii_digit() || b == b'-') {
        send(json!({"t": "exit", "app": app, "why": "not an app id"}));
        return;
    }
    if with_host(|h| h.view.is_none()).unwrap_or(false) {
        STARTING.with(|s| s.set(true));
        let made = create_view();
        STARTING.with(|s| s.set(false));
        match made {
            Ok(view) => {
                with_host(|h| h.view = Some(view));
            }
            Err(e) => {
                log(format!("WebView2 could not start: {e}"));
                send(json!({"t": "exit", "app": app, "why": "webview2"}));
                return;
            }
        }
    }
    with_host(|h| {
        h.app = Some(app.to_string());
        h.last_hash = 0;
        let view = h.view.as_ref().unwrap();
        let url = format!("https://{HOST_NAME}/app/index.html?app={app}");
        let url = CoTaskMemPWSTR::from(url.as_str());
        unsafe {
            if let Ok(w8) = view.webview.cast::<ICoreWebView2_8>() {
                let _ = w8.SetIsMuted(false);
            }
            if let Err(e) = view.webview.Navigate(*url.as_ref().as_pcwstr()) {
                log(format!("navigate failed: {e}"));
            }
        }
    });
    with_host(|h| h.took = Default::default());
    log(format!("opened {app}"));
}

fn close() {
    with_host(|h| {
        if h.app.take().is_some() {
            if let Some(view) = &h.view {
                unsafe {
                    if let Ok(w8) = view.webview.cast::<ICoreWebView2_8>() {
                        let _ = w8.SetIsMuted(true);
                    }
                    let _ = view.webview.Navigate(w!("about:blank"));
                }
            }
            let (n, new, all, longest) = h.took;
            log(format!("closed ({new} new pictures of {n}, {} ms each, the longest {} ms)", all.as_millis() / u128::from(n.max(1)), longest.as_millis()));
        }
    });
}

fn create_view() -> Result<View, String> {
    let (hwnd, phone, debug, render) = with_host(|h| (h.hwnd, h.phone.clone(), h.debug, h.render.is_some())).unwrap();
    // Our own profile (phone-kit keeps its own); --render gets another, so previews never touch the game's.
    let data = std::env::var_os("LOCALAPPDATA")
        .map(PathBuf::from)
        .unwrap_or_else(std::env::temp_dir)
        .join("ViceLiving")
        .join(if render { "WebView2-render" } else { "WebView2" });
    let data_w = CoTaskMemPWSTR::from(data.to_string_lossy().as_ref());
    let options = CoreWebView2EnvironmentOptions::default();
    unsafe {
        options.set_additional_browser_arguments(
            "--disable-background-timer-throttling --disable-renderer-backgrounding \
             --disable-backgrounding-occluded-windows --autoplay-policy=no-user-gesture-required"
                .to_string()
                + &std::env::var("VL_PHONE_ARGS").map(|x| format!(" {x}")).unwrap_or_default(),
        );
    }
    let options: ICoreWebView2EnvironmentOptions = options.into();

    let (tx, rx) = mpsc::channel();
    CreateCoreWebView2EnvironmentCompletedHandler::wait_for_async_operation(
        Box::new(move |handler| unsafe {
            CreateCoreWebView2EnvironmentWithOptions(None, *data_w.as_ref().as_pcwstr(), &options, &handler)
                .map_err(webview2_com::Error::WindowsError)
        }),
        Box::new(move |code, env| {
            code?;
            tx.send(env.ok_or_else(|| windows::core::Error::from(E_POINTER))).expect("channel");
            Ok(())
        }),
    )
    .map_err(|e| format!("{e:?} (is the Microsoft Edge WebView2 Runtime installed?)"))?;
    let env = rx.recv().map_err(|e| e.to_string())?.map_err(|e| e.to_string())?;

    let (tx, rx) = mpsc::channel();
    CreateCoreWebView2ControllerCompletedHandler::wait_for_async_operation(
        Box::new(move |handler| unsafe {
            env.CreateCoreWebView2Controller(hwnd, &handler).map_err(webview2_com::Error::WindowsError)
        }),
        Box::new(move |code, c| {
            code?;
            tx.send(c.ok_or_else(|| windows::core::Error::from(E_POINTER))).expect("channel");
            Ok(())
        }),
    )
    .map_err(|e| format!("{e:?}"))?;
    let controller = rx.recv().map_err(|e| e.to_string())?.map_err(|e| e.to_string())?;

    unsafe {
        // Exact pixels whatever the monitor's scale: 1.0 raster scale, 2x zoom.
        if let Ok(c3) = controller.cast::<ICoreWebView2Controller3>() {
            let _ = c3.SetShouldDetectMonitorScaleChanges(false);
            let _ = c3.SetRasterizationScale(1.0);
        }
        controller.SetBounds(RECT { left: 0, top: 0, right: W, bottom: H }).map_err(|e| e.to_string())?;
        controller.SetZoomFactor(ZOOM).map_err(|e| e.to_string())?;
        controller.SetIsVisible(true).map_err(|e| e.to_string())?;
        if let Ok(c2) = controller.cast::<ICoreWebView2Controller2>() {
            let _ = c2.SetDefaultBackgroundColor(COREWEBVIEW2_COLOR { A: 255, R: 0, G: 0, B: 0 });
        }
    }
    let webview = unsafe { controller.CoreWebView2() }.map_err(|e| e.to_string())?;

    unsafe {
        let settings = webview.Settings().map_err(|e| e.to_string())?;
        let _ = settings.SetAreDefaultContextMenusEnabled(false);
        let _ = settings.SetAreDevToolsEnabled(debug);
        let _ = settings.SetIsStatusBarEnabled(false);
        let _ = settings.SetIsZoomControlEnabled(false);
        let _ = settings.SetAreDefaultScriptDialogsEnabled(false);
        // Vice Living's phone folder is served as https://app.vice-living/ (pages in app\, the page kit in sdk\, photos
        // in their own folders: homes\, cars\, furniture\, biz\, clothes\, pets\).
        let w3 = webview.cast::<ICoreWebView2_3>().map_err(|e| e.to_string())?;
        let folder = CoTaskMemPWSTR::from(phone.to_string_lossy().as_ref());
        w3.SetVirtualHostNameToFolderMapping(w!("app.vice-living"), *folder.as_ref().as_pcwstr(), COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_ALLOW)
            .map_err(|e| e.to_string())?;
    }

    // The page kit, put into every page before its own scripts run.
    let sdk = std::fs::read_to_string(phone.join("sdk").join("vl-phone.js")).map_err(|e| format!("cannot read sdk\\vl-phone.js: {e}"))?;
    let boot = format!("if (location.host === '{HOST_NAME}') {{\n{sdk}\n}}");
    let wv = webview.clone();
    AddScriptToExecuteOnDocumentCreatedCompletedHandler::wait_for_async_operation(
        Box::new(move |handler| unsafe {
            let js = CoTaskMemPWSTR::from(boot.as_str());
            wv.AddScriptToExecuteOnDocumentCreated(*js.as_ref().as_pcwstr(), &handler).map_err(webview2_com::Error::WindowsError)
        }),
        Box::new(|code, _id| code),
    )
    .map_err(|e| format!("{e:?}"))?;

    // Messages from the page: calls into the game, closing the app, logs.
    unsafe {
        let mut token = 0i64;
        webview
            .add_WebMessageReceived(
                &WebMessageReceivedEventHandler::create(Box::new(|_wv, args| {
                    let Some(args) = args else { return Ok(()) };
                    let mut source = PWSTR::null();
                    if args.Source(&mut source).is_ok() {
                        let source = CoTaskMemPWSTR::from(source).to_string();
                        if !source.starts_with(&format!("https://{HOST_NAME}/")) {
                            return Ok(());
                        }
                    }
                    let mut msg = PWSTR::null();
                    if args.WebMessageAsJson(&mut msg).is_ok() {
                        let msg = CoTaskMemPWSTR::from(msg).to_string();
                        if let Ok(v) = serde_json::from_str::<Value>(&msg) {
                            from_page(v);
                        }
                    }
                    Ok(())
                })),
                &mut token,
            )
            .map_err(|e| e.to_string())?;
        // Only our pages: anything else is refused before it loads.
        webview
            .add_NavigationStarting(
                &NavigationStartingEventHandler::create(Box::new(|_wv, args| {
                    let Some(args) = args else { return Ok(()) };
                    let mut uri = PWSTR::null();
                    args.Uri(&mut uri)?;
                    let uri = CoTaskMemPWSTR::from(uri).to_string();
                    if !(uri.starts_with(&format!("https://{HOST_NAME}/")) || uri == "about:blank") {
                        log(format!("refused navigation to {uri}"));
                        args.SetCancel(true)?;
                    }
                    Ok(())
                })),
                &mut token,
            )
            .map_err(|e| e.to_string())?;
        webview
            .add_NewWindowRequested(
                &NewWindowRequestedEventHandler::create(Box::new(|_wv, args| {
                    if let Some(args) = args {
                        args.SetHandled(true)?;
                    }
                    Ok(())
                })),
                &mut token,
            )
            .map_err(|e| e.to_string())?;
    }
    log("WebView2 started");
    Ok(View { controller, webview })
}

fn from_page(v: Value) {
    let app = with_host(|h| h.app.clone()).flatten();
    match v["t"].as_str().unwrap_or("") {
        "call" if v["fn"].as_str().is_some_and(|f| f.starts_with("file.")) => post_to_page(&file_call(&v)),
        "call" if v["fn"].as_str() == Some("phone.version") => {
            post_to_page(&json!({"t": "reply", "id": v["id"], "ok": true, "v": VERSION}))
        }
        "call" => send(json!({
            "t": "call",
            "id": v["id"],
            "app": app,
            "fn": v["fn"],
            "args": v.get("args").cloned().unwrap_or(json!([])),
        })),
        "exit" => send(json!({"t": "exit", "app": app})),
        "emit" => send(json!({"t": "emit", "app": app, "name": v["name"], "v": v["v"]})),
        "log" => log(format!("[{}] {}", app.unwrap_or_default(), v["m"].as_str().unwrap_or(""))),
        other => log(format!("unknown page message {other}")),
    }
}

const FILE_READ_MAX: u64 = 8 << 20;
const FILE_WRITE_MAX: usize = 64 << 10;
const DESIGN_MAX: usize = 128 << 10;

/// file.read(name) and file.append(name, text), for the files in FILES only. Answered here; the game is not involved.
/// A home design another player shared (1.25), from the page: plain text in the design format and nothing else, put into the
/// player's own designs under a name that isn't taken. Vice Living reads it like any design from somebody else.
fn design_name(raw: &str) -> String {
    let s: String = raw.chars().filter(|c| c.is_alphanumeric() || " _-()'&".contains(*c)).take(60).collect();
    s.trim().to_string()
}
fn design_ok(text: &str) -> bool {
    text.len() <= DESIGN_MAX
        && text.lines().count() <= 900
        && text.lines().all(|l| {
            let l = l.trim();
            l.is_empty()
                || l.starts_with('#')
                || ["piece|", "house|", "moved|"].iter().any(|k| l.starts_with(k))
                || ["name", "plan", "clear"].iter().any(|k| l.strip_prefix(k).is_some_and(|r| r.trim_start().starts_with('=')))
        })
        && text.lines().any(|l| l.trim().starts_with("plan"))
}
fn save_design(raw: &str, text: &str) -> Result<String, String> {
    let name = design_name(raw);
    if name.is_empty() || !design_ok(text) {
        return Err("that isn't a home design".into());
    }
    let folder = with_host(|h| h.phone.parent().map(|p| p.join("designs"))).flatten().ok_or("not ready")?;
    std::fs::create_dir_all(&folder).map_err(|e| e.to_string())?;
    for n in 1..100 {
        let file = if n == 1 { name.clone() } else { format!("{name} {n}") };
        let path = folder.join(format!("{file}.txt"));
        match std::fs::read(&path) {
            Ok(there) if there == text.as_bytes() => return Ok(file), // the same one, got before
            Ok(_) => continue,
            Err(_) => return std::fs::write(&path, text.as_bytes()).map(|_| file).map_err(|e| e.to_string()),
        }
    }
    Err("too many of that name".into())
}

fn file_call(v: &Value) -> Value {
    let id = v["id"].clone();
    let reply = |ok: bool, val: Value| json!({"t": "reply", "id": id, "ok": ok, "v": val});
    let op = v["fn"].as_str().unwrap_or("").trim_start_matches("file.");
    let name = v["args"][0].as_str().unwrap_or("");
    if op == "design" {
        return match save_design(name, v["args"][1].as_str().unwrap_or("")) {
            Ok(file) => reply(true, json!(file)),
            Err(e) => reply(false, json!(e)),
        };
    }
    let Some(&(_, file, can_append)) = FILES.iter().find(|f| f.0 == name) else {
        return reply(false, json!(format!("no file {name}")));
    };
    let Some(path) = with_host(|h| h.phone.join(file)) else { return reply(false, json!("not ready")) };
    match op {
        "read" => match std::fs::metadata(&path) {
            Err(_) => reply(true, Value::Null),
            Ok(m) if m.len() > FILE_READ_MAX => reply(false, json!(format!("{name} is too big"))),
            Ok(_) => match std::fs::read(&path) {
                Ok(bytes) => reply(true, json!(String::from_utf8_lossy(&bytes))),
                Err(_) => reply(true, Value::Null), // being replaced right now: like missing, ask again
            },
        },
        "append" => {
            if !can_append {
                return reply(false, json!(format!("{name} is read only")));
            }
            let text = v["args"][1].as_str().unwrap_or("");
            if text.len() > FILE_WRITE_MAX {
                return reply(false, json!("too much text"));
            }
            let done = std::fs::OpenOptions::new()
                .create(true)
                .append(true)
                .open(&path)
                .and_then(|mut f| std::io::Write::write_all(&mut f, text.as_bytes()));
            match done {
                Ok(()) => reply(true, json!(true)),
                Err(e) => reply(false, json!(e.to_string())),
            }
        }
        _ => reply(false, json!(format!("unknown call file.{op}"))),
    }
}

fn start_capture() {
    let started = with_host(|h| {
        let view = h.view.as_ref()?;
        h.capturing = true;
        h.last_capture = Instant::now();
        Some(view.webview.clone())
    })
    .flatten();
    if let Some(webview) = started {
        if let Err(e) = capture::jpeg(&webview, Box::new(done_capture)) {
            log(format!("capture failed: {e}"));
            with_host(|h| h.capturing = false);
        }
    }
}

fn done_capture(bytes: Option<Vec<u8>>) {
    let next = with_host(|h| {
        h.capturing = false;
        let took = h.last_capture.elapsed();
        h.took = (h.took.0 + 1, h.took.1, h.took.2 + took, h.took.3.max(took));
        let bytes = bytes?;
        h.app.as_ref()?;
        let mut hasher = DefaultHasher::new();
        bytes.hash(&mut hasher);
        let hash = hasher.finish();
        if hash == h.last_hash && h.render.is_none() {
            return None;
        }
        h.last_hash = hash;
        h.took.1 += 1;
        h.seq += 1;
        Some((h.frames.clone(), format!("f{}.jpg", h.seq), bytes, h.seq))
    })
    .flatten();
    let Some((dir, name, bytes, seq)) = next else { return };
    let for_the_game = with_host(|h| h.render.is_none()).unwrap_or(true);
    // (Counted on from another number in every run: a helper that was started again must not begin with the same sizes.)
    let own = if for_the_game { own_size::give(&bytes, u64::from(std::process::id()) * 7 + seq) } else { None };
    let (bytes, w, h) = own.unwrap_or((bytes, W, H));
    if let Err(e) = write_atomic(&dir, &name, &bytes) {
        log(format!("cannot write a frame: {e}"));
        with_host(|h| h.last_hash = 0); // or the same picture would never be tried again
        return;
    }
    if seq > FRAMES_KEPT {
        let _ = std::fs::remove_file(dir.join(format!("f{}.jpg", seq - FRAMES_KEPT)));
    }
    send(json!({"t": "frame", "path": format!("vice_living/frames/{name}"), "seq": seq, "bytes": bytes.len(), "w": w, "h": h}));
    let finished = with_host(|h| {
        if let Some((want, got)) = &mut h.render {
            *got += 1;
            if *got >= *want {
                h.quit = true;
                return true;
            }
        }
        false
    })
    .unwrap_or(false);
    if finished {
        unsafe { PostQuitMessage(0) };
    }
}

fn write_atomic(dir: &Path, name: &str, bytes: &[u8]) -> std::io::Result<()> {
    let tmp = dir.join(format!("{name}.tmp"));
    std::fs::write(&tmp, bytes)?;
    std::fs::rename(&tmp, dir.join(name))
}
