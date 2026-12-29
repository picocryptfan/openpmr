// OpenPMR in its own window: the page in web/, built in, and the radio's link in a hub (link/src/hub.rs) that link.js's
// NativeTransport and the rigctld server use. One instance only, so two windows never fight over the radio's port.
#![cfg_attr(not(debug_assertions), windows_subsystem = "windows")]

mod commands;
#[cfg_attr(not(target_os = "linux"), allow(dead_code))]
mod stick;

use openpmr_link::{hub, reach, remote, rigctld, road, serial};
use tauri::Manager;

const _: () = assert!(!openpmr_link::far::AWAY_TEST, "the app is never built with the test from away");

/// A file of the firmware built into the app (`firmware/` beside the page), from the app's embedded files. The page
/// can't fetch() its own files in the Linux webview (6 Dec 2026: the app said no firmware came with it), so it asks here.
#[tauri::command]
fn builtin_firmware(app: tauri::AppHandle, name: String) -> Result<Vec<u8>, String> {
    if name != "manifest.json" && name != "FW-NEW.bin" {
        return Err("not a file of the built-in firmware".into());
    }
    app.asset_resolver().get(format!("firmware/{name}")).map(|a| a.bytes).ok_or_else(|| "none".into())
}

/// A drive the update stick may go on, with what the page should offer for it (stick.rs).
#[derive(serde::Serialize)]
struct StickDrive {
    #[serde(flatten)]
    drive: stick::Drive,
    plan: stick::Plan,
}

/// The removable USB drives, never a system or internal disk (stick::usb_drives says how).
#[tauri::command(async)]
fn stick_list() -> Result<Vec<StickDrive>, String> {
    #[cfg(target_os = "linux")]
    return Ok(stick::device::list()?.into_iter().map(|d| StickDrive { plan: stick::plan(&d), drive: d }).collect());
    #[cfg(not(target_os = "linux"))]
    Err("Making the stick from the app works on Linux only for now: use the steps in docs/install.md.".into())
}

/// The app's own format dialog, over the main window: a native dialog the page can't answer (tauri-plugin-dialog,
/// whose commands the page has no permission for in capabilities/default.json).
#[cfg(target_os = "linux")]
struct DialogAsk(tauri::WebviewWindow);

#[cfg(target_os = "linux")]
impl stick::Ask for DialogAsk {
    fn ask(&self, title: &str, text: &str) -> stick::Answer {
        use std::sync::mpsc::RecvTimeoutError;
        use tauri_plugin_dialog::{DialogExt, MessageDialogButtons, MessageDialogKind, MessageDialogResult};
        let (tx, rx) = std::sync::mpsc::channel();
        self.0
            .dialog()
            .message(text)
            .title(title)
            .kind(MessageDialogKind::Warning)
            .buttons(MessageDialogButtons::OkCancelCustom(stick::ASK_ERASE.into(), stick::ASK_LEAVE.into()))
            .parent(&self.0)
            .show_with_result(move |r| {
                let _ = tx.send(r);
            });
        // only the Erase button's own result is an Erase; anything else leaves the drive alone
        match rx.recv_timeout(std::time::Duration::from_secs(stick::ASK_SECS)) {
            Ok(MessageDialogResult::Custom(b)) if b == stick::ASK_ERASE => stick::Answer::Erase,
            Ok(_) => stick::Answer::Leave,
            Err(RecvTimeoutError::Timeout) => stick::Answer::TimedOut,
            Err(RecvTimeoutError::Disconnected) => stick::Answer::Closed,
        }
    }
}

/// A format's confirmation: the app's own dialog names the drive (it must still be listed with that key and a
/// "format" plan), and only its Erase click gives the one-time token stick_make needs to format (stick::confirm_format).
#[tauri::command(async)]
fn stick_confirm(window: tauri::WebviewWindow, confirm: tauri::State<'_, stick::Confirm>, key: String) -> Result<String, String> {
    #[cfg(target_os = "linux")]
    return stick::confirm_format(&confirm, stick::device::list, &key, &DialogAsk(window), stick::device::token, stick::now_secs);
    #[cfg(not(target_os = "linux"))]
    {
        let _ = (window, confirm, key);
        Err("Making the stick from the app works on Linux only for now.".into())
    }
}

/// Writes FW-NEW.bin (made as tools/make-update.py makes it) to the drive picked, formatting it first only with the
/// token from the app's format dialog for that drive (stick_confirm). The drive must still be listed with the same key
/// (serial, path, model, size and layout) and plan, or nothing is written.
#[tauri::command(async)]
fn stick_make(confirm: tauri::State<'_, stick::Confirm>, key: String, image: Vec<u8>, format: bool, token: Option<String>) -> Result<String, String> {
    stick::allow_format(&confirm, format, token.as_deref(), &key, stick::now_secs())?;
    let file = stick::update_file(&image).map_err(|e| format!("This file can't go on the stick: {}", e.join("; ")))?;
    #[cfg(target_os = "linux")]
    return stick::device::make(&key, &file, format);
    #[cfg(not(target_os = "linux"))]
    {
        let _ = (key, file, format);
        Err("Making the stick from the app works on Linux only for now.".into())
    }
}

fn main() {
    let args: Vec<String> = std::env::args().skip(1).collect();
    // Answered before any window or display is touched, so they work headless.
    if args.iter().any(|a| a == "--version" || a == "-V") {
        println!("OpenPMR {}", env!("CARGO_PKG_VERSION"));
        return;
    }
    if args.iter().any(|a| a == "--list-radios") {
        match serial::list_radios() {
            Ok(found) if found.is_empty() => println!("No radio found on USB."),
            Ok(found) => found.iter().for_each(|f| println!("{} {} {:04x}:{:04x}", f.path, f.model, f.vid, f.pid)),
            Err(e) => println!("Could not list serial ports: {e}"),
        }
        return;
    }
    tauri::Builder::default()
        .plugin(tauri_plugin_single_instance::init(|app, _args, _cwd| {
            // A second start brings the first window forward instead of opening another.
            if let Some(w) = app.get_webview_window("main") {
                let _ = w.unminimize();
                let _ = w.show();
                let _ = w.set_focus();
            }
        }))
        .plugin(tauri_plugin_dialog::init())
        .manage(hub::Hubs::default())
        // a reload ends the old page's link; a change of the address after the # is not a load
        .on_page_load(|webview, load| {
            if load.event() == tauri::webview::PageLoadEvent::Started {
                webview.state::<commands::Reach>().end();
                if let Some(h) = webview.state::<hub::Hubs>().page_loads() {
                    std::thread::spawn(move || h.close()); // it writes to the port: not on the window's own thread
                }
            }
        })
        .manage(remote::Remotes::default())
        .manage(commands::Reach::default())
        .setup(|app| {
            commands::at_start(app.handle());
            Ok(())
        })
        .manage(rigctld::Rigctld::default())
        .manage(stick::Confirm::default())
        .invoke_handler(tauri::generate_handler![
            commands::serial_find,
            commands::hub_open,
            commands::hub_write,
            commands::hub_close,
            commands::remote_status,
            commands::remote_switch,
            commands::remote_code,
            commands::remote_level,
            commands::remote_let,
            commands::remote_remove,
            commands::remote_away,
            commands::remote_round,
            commands::remote_stay,
            commands::remote_cut,
            commands::remote_stop_seen,
            commands::home_list,
            commands::home_pair,
            commands::home_forget,
            commands::home_open,
            commands::home_stop,
            commands::rigctld_start,
            commands::rigctld_stop,
            commands::rigctld_reply,
            commands::rigctld_quiet,
            builtin_firmware,
            stick_list,
            stick_confirm,
            stick_make
        ])
        .build(tauri::generate_context!())
        .expect("OpenPMR could not open its window")
        .run(|app, event| {
            if let tauri::RunEvent::Exit = event {
                app.state::<commands::Reach>().end(); // nothing goes on calling
                app.state::<remote::Remotes>().stop(); // each device hears that this computer is off, not a dead line
            }
        });
}
